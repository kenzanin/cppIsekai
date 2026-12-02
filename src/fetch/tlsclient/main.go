//go:build cgo

// Command tlsclient builds as a c-shared library (libtlsc.so) exposing a
// MessagePack ABI for cppIsekai's tls-client fetch engine. Both directions
// pass (pointer, length): MessagePack carries raw bytes and may contain NUL.
//
package main

/*
#include <stdlib.h>
*/
import "C"

import (
	"bytes"
	"context"
	"fmt"
	"log"
	"strings"
	"sync"
	"time"
	"unsafe"

	http "github.com/bogdanfinn/fhttp"
	tls_client "github.com/bogdanfinn/tls-client"
	"github.com/bogdanfinn/tls-client/profiles"
	"github.com/vmihailenco/msgpack/v5"
)

func main() {}

type spec struct {
	Profile         string      `msgpack:"profile"`
	URL             string      `msgpack:"url"`
	Method          string      `msgpack:"method"`
	Headers         [][2]string `msgpack:"headers"`
	HeaderOrder     []string    `msgpack:"header_order"`
	Body            []byte      `msgpack:"body"`
	Proxy           string      `msgpack:"proxy"`
	TimeoutS        int         `msgpack:"timeout_s"`
	FollowRedirects bool        `msgpack:"follow_redirects"`
	MaxBody         int         `msgpack:"max_body"`
}

type result struct {
	Status  int               `msgpack:"status"`
	Headers map[string]string `msgpack:"headers"`
	Body    []byte            `msgpack:"body"` // bin: raw bytes, no UTF-8 pass through text JSON
	BodyLen int               `msgpack:"body_len"`
	Error   string            `msgpack:"error"`
}

func familyUA(profile string) string {
	p := strings.ToLower(profile)
	switch {
	case strings.HasPrefix(p, "firefox") || strings.HasPrefix(p, "ff"):
		return "Mozilla/5.0 (X11; Linux x86_64; rv:148.0) Gecko/20100101 Firefox/148.0"
	case strings.HasPrefix(p, "safari") || strings.HasPrefix(p, "ios") || strings.HasPrefix(p, "ipad") || strings.HasPrefix(p, "mac"):
		return "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/16.6 Safari/605.1.15"
	default:
		return "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36"
	}
}

func profileFor(name string) profiles.ClientProfile {
	if p, ok := profiles.MappedTLSClients[name]; ok {
		return p
	}
	return profiles.DefaultClientProfile
}

// Clients are cached per (profile, proxy, follow): CF throttles repeated full
// TLS handshakes from one process (fanfox: ~25%% connection resets per fresh
// client, 0 with keep-alive). Timeouts are per-request via context.
var clientCache sync.Map // key -> tls_client.HttpClient

func cachedClient(profile, proxy string, follow bool) (tls_client.HttpClient, error) {
	key := profile + "\x1f" + proxy + "\x1f" + fmt.Sprint(follow)
	if v, ok := clientCache.Load(key); ok {
		return v.(tls_client.HttpClient), nil
	}
	opts := []tls_client.HttpClientOption{
		tls_client.WithCookieJar(tls_client.NewCookieJar()),
		tls_client.WithClientProfile(profileFor(profile)),
	}
	if proxy != "" {
		opts = append(opts, tls_client.WithProxyUrl(proxy))
	}
	if !follow {
		opts = append(opts, tls_client.WithNotFollowRedirects())
	}
	c, err := tls_client.NewHttpClient(tls_client.NewNoopLogger(), opts...)
	if err != nil {
		return nil, err
	}
	clientCache.Store(key, c)
	return c, nil
}

//export tlsc_fetch
func tlsc_fetch(specPtr *C.char, specLen C.int, outLen *C.int) *C.char {
	specBytes := C.GoBytes(unsafe.Pointer(specPtr), specLen)
	var s spec
	parseErr := msgpack.Unmarshal(specBytes, &s)
	resp := func(r result) *C.char {
		if r.Headers == nil {
			r.Headers = map[string]string{}
		}
		if r.Body == nil {
			r.Body = []byte{}
		}
		out, err := msgpack.Marshal(r)
		if err != nil {
			out, _ = msgpack.Marshal(result{Error: "msgpack marshal: " + err.Error()})
		}
		*outLen = C.int(len(out))
		// never log spec or body: tokens and binary live there.
		log.Printf("TLSC <- cpp: url=%q profile=%q method=%q headers=%d bytes=%d parse=%q",
			s.URL, s.Profile, s.Method, len(s.Headers), specLen, fmt.Sprint(parseErr))
		log.Printf("TLSC -> cpp: status=%d body_len=%d err=%q bytes=%d", r.Status, r.BodyLen, r.Error, len(out))
		return (*C.char)(C.CBytes(out))
	}

	if parseErr != nil {
		return resp(result{Error: "bad spec msgpack: " + parseErr.Error()})
	}
	if s.URL == "" {
		return resp(result{Error: "empty url"})
	}
	method := s.Method
	if method == "" {
		method = http.MethodGet
	}
	timeout := time.Duration(s.TimeoutS) * time.Second
	if timeout <= 0 {
		timeout = 30 * time.Second
	}

	client, err := cachedClient(s.Profile, s.Proxy, s.FollowRedirects)
	if err != nil {
		return resp(result{Error: "client init: " + err.Error()})
	}

	bodyReader := bytes.NewReader(s.Body)
	req, err := http.NewRequest(method, s.URL, bodyReader)
	if err != nil {
		return resp(result{Error: "new request: " + err.Error()})
	}
	ctx, cancel := context.WithTimeout(context.Background(), timeout)
	defer cancel()
	req = req.WithContext(ctx)

	hasUA := false
	hasAccept := false
	for _, kv := range s.Headers {
		if strings.EqualFold(kv[0], "user-agent") {
			hasUA = true
		}
		if strings.EqualFold(kv[0], "accept") {
			hasAccept = true
		}
		req.Header.Set(kv[0], kv[1])
	}
	if !hasUA {
		req.Header.Set("User-Agent", familyUA(s.Profile))
	}
	if !hasAccept {
		req.Header.Set("Accept", "text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8")
	}
	req.Header.Set("Accept-Language", "en-US,en;q=0.9")
	if len(s.HeaderOrder) > 0 {
		req.Header[http.HeaderOrderKey] = s.HeaderOrder
	}

	respHTTP, err := client.Do(req)
	if err != nil {
		return resp(result{Error: err.Error()})
	}
	defer respHTTP.Body.Close()

	buf := make([]byte, 0, 32*1024)
	tmp := make([]byte, 32*1024)
	for {
		n, rerr := respHTTP.Body.Read(tmp)
		if n > 0 {
			buf = append(buf, tmp[:n]...)
		}
		if rerr != nil {
			break
		}
	}

	bodyLen := len(buf)
	trunc := bodyLen
	if s.MaxBody > 0 && bodyLen > s.MaxBody {
		trunc = s.MaxBody
	}

	headers := map[string]string{}
	for k, v := range respHTTP.Header {
		headers[strings.ToLower(k)] = strings.Join(v, ", ")
	}

	return resp(result{
		Status:  respHTTP.StatusCode,
		Headers: headers,
		Body:    buf[:trunc],
		BodyLen: bodyLen,
	})
}

//export tlsc_free
func tlsc_free(p *C.char) {
	if p != nil {
		C.free(unsafe.Pointer(p))
	}
}
