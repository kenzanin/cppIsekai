local c = require("common")
return function()
  return { ok = true, data = require("genres").names }
end
