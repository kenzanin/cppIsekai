function handle(req)
  return { ok = true, data = {
    debug = type(debug), dofile = type(dofile), loadfile = type(loadfile),
    io_lines = type(io and io.lines), require = type(require) } }
end
