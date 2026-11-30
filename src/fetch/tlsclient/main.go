//go:build cgo
// Command tlsclient builds as a c-shared library (libtlsc.so) exposing a
// JSON-text ABI for cppIsekai's tls-client fetch engine.
package main

/*
#include <stdlib.h>
*/
import "C"

import (
	"encoding/json"
	"unsafe"
	"strings"
	"time"

	http "github.com/bogdanfinn/fhttp"
	tls_client "github.com/bogdanfinn/tls-client"
	"github.com/bogdanfinn/tls-client/profiles"
)

func main() {}

type spec struct {
	Profile         string    `json:"profile"`
	URL             string    `json:"url"`
	Method          string    `json:"method"`
	Headers         [][2]string `json:"headers"`
	HeaderOrder     []string  `json:"header_order"`
	Body            string    `json:"body"`
	Proxy           string    `json:"proxy"`
	TimeoutS        int       `json:"timeout_s"`
	FollowRedirects bool      `json:"follow_redirects"`
	MaxBody         int       `json:"max_body"`
}

type result struct {
	Status   int                 `json:"status"`
	Headers  map[string][]string `json:"headers"`
	Body     string              `json:"body"`
	BodyLen  int                 `json:"body_len"`
	Error    string              `json:"error"`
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
	// fall back to the library default profile
	return profiles.DefaultClientProfile
}

//export tlsc_fetch
func tlsc_fetch(specJSON *C.char) *C.char {
	resp := func(r result) *C.char {
		out, _ := json.Marshal(r)
		return C.CString(string(out))
	}

	var s spec
	if err := json.Unmarshal([]byte(C.GoString(specJSON)), &s); err != nil {
		return resp(result{Error: "bad spec json: " + err.Error()})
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

	jar := tls_client.NewCookieJar()
	opts := []tls_client.HttpClientOption{
		tls_client.WithTimeoutSeconds(int(timeout.Seconds())),
		tls_client.WithCookieJar(jar),
		tls_client.WithClientProfile(profileFor(s.Profile)),
	}
	if s.Proxy != "" {
		opts = append(opts, tls_client.WithProxyUrl(s.Proxy))
	}
	if !s.FollowRedirects {
		opts = append(opts, tls_client.WithNotFollowRedirects())
	}
	client, err := tls_client.NewHttpClient(tls_client.NewNoopLogger(), opts...)
	if err != nil {
		return resp(result{Error: "client init: " + err.Error()})
	}

	var bodyReader *strings.Reader
	if s.Body != "" {
		bodyReader = strings.NewReader(s.Body)
	} else {
		bodyReader = strings.NewReader("")
	}
	req, err := http.NewRequest(method, s.URL, bodyReader)
	if err != nil {
		return resp(result{Error: "new request: " + err.Error()})
	}

	hasUA := false
	hasAccept := false
	for _, kv := range s.Headers {
		if len(kv) != 2 {
			continue
		}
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
	body := string(buf[:trunc])

	headers := map[string][]string{}
	for k, v := range respHTTP.Header {
		headers[strings.ToLower(k)] = v
	}

	return resp(result{
		Status:   respHTTP.StatusCode,
		Headers:  headers,
		Body:     body,
		BodyLen:  bodyLen,
	})
}

//export tlsc_profiles
func tlsc_profiles() *C.char {
	keys := make([]string, 0, len(profiles.MappedTLSClients))
	for k := range profiles.MappedTLSClients {
		keys = append(keys, k)
	}
	out, _ := json.Marshal(keys)
	return C.CString(string(out))
}

//export tlsc_free
func tlsc_free(p *C.char) {
	if p != nil {
		C.free(unsafe.Pointer(p))
	}
}
