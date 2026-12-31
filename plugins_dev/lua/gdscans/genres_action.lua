local c = require("common")
return function()
  local names = require("genres").names
  return { ok = true, data = names }
end
