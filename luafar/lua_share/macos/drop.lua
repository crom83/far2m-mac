-- macos/drop.lua
-- far2m-mac: files dragged from Finder onto a far2m panel.
-- Called through a macro posted by far/src/macos/FinderIntegration.cpp:
--   require("macos.drop").Drop({ "/path/a", "/path/b" }, column, row)
-- Asks Copy / Move / Cancel, checks name collisions itself, then lets Finder
-- do the work in the background (its own progress window for long copies).

local F = far.Flags
local band = bit64.band

local M = {}

local function basename(path)
  return path:match("([^/]+)/*$") or path
end

local function exists(path)
  return win.GetFileAttr(path) ~= nil
end

local function shquote(s)
  return "'" .. s:gsub("'", [['\'']]) .. "'"
end

-- AppleScript run by osascript: argv = op, replacing, dest, sources...
local SCRIPT = [[
on run argv
  set op to item 1 of argv
  set replacingItems to (item 2 of argv is "yes")
  set dest to (POSIX file (item 3 of argv)) as alias
  set srcs to {}
  repeat with i from 4 to count of argv
    set end of srcs to ((POSIX file (item i of argv)) as alias)
  end repeat
  try
    tell application "Finder"
      if op is "move" then
        move srcs to dest replacing replacingItems
      else
        duplicate srcs to dest replacing replacingItems
      end if
    end tell
  on error errMsg
    display alert "far2m: " & op & " failed" message errMsg as warning
  end try
end run
]]

-- The panel under (column, row), or the active one; nil for plugin/hidden panels
local function TargetPanel(column, row)
  local found
  for _, code in ipairs { 1, 0 } do -- 1 = active, 0 = passive
    local info = panel.GetPanelInfo(nil, code)
    if info and band(info.Flags, F.PFLAGS_VISIBLE) ~= 0 then
      local r = info.PanelRect
      if column >= r.left and column <= r.right and row >= r.top and row <= r.bottom then
        found = { code = code, info = info }
        break
      end
      found = found or { code = code, info = info }
    end
  end
  if not found or band(found.info.Flags, F.PFLAGS_PLUGIN) ~= 0 then
    return nil
  end
  local dir = panel.GetPanelDirectory(nil, found.code)
  return dir and dir.Name ~= "" and dir.Name or nil
end

function M.Drop(files, column, row)
  if #files == 0 then return end
  if not Area.Shell then
    far.Message("Drop files on a file panel", "far2m", nil, "w")
    return
  end

  local dest = TargetPanel(column, row)
  if not dest then
    far.Message("Files can be dropped only on a file system panel", "far2m", nil, "w")
    return
  end
  dest = dest:gsub("(.)/+$", "%1")

  -- Dropping files onto the folder they are already in does nothing useful
  local sources, collisions = {}, {}
  for _, src in ipairs(files) do
    local target = (dest == "/" and "" or dest) .. "/" .. basename(src)
    if target ~= src:gsub("/+$", "") then
      sources[#sources + 1] = src
      if exists(target) then collisions[#collisions + 1] = basename(src) end
    end
  end
  if #sources == 0 then return end

  local what = #sources == 1 and ('"' .. basename(sources[1]) .. '"') or (#sources .. " items")
  local choice = far.Message(what .. "\nto\n" .. dest, "Drop from Finder", "&Copy;&Move;Cancel")
  if choice ~= 1 and choice ~= 2 then return end
  local op = choice == 2 and "move" or "copy"

  local replacing = "no"
  if #collisions > 0 then
    local list = table.concat(collisions, "\n", 1, math.min(#collisions, 8))
    if #collisions > 8 then list = list .. "\n... (" .. #collisions .. " in total)" end
    local c = far.Message("Already exist in " .. dest .. ":\n" .. list,
      "Drop from Finder", "&Replace;&Skip;Cancel", "w")
    if c == 1 then
      replacing = "yes"
    elseif c == 2 then
      local skip = {}
      for _, name in ipairs(collisions) do skip[name] = true end
      local rest = {}
      for _, src in ipairs(sources) do
        if not skip[basename(src)] then rest[#rest + 1] = src end
      end
      sources = rest
      if #sources == 0 then return end
    else
      return
    end
  end

  local args = { "osascript", "-", op, replacing, shquote(dest) }
  for _, src in ipairs(sources) do args[#args + 1] = shquote(src) end
  local cmd = table.concat(args, " ") .. " >/dev/null 2>&1 <<'FAR2M_DROP_EOF'\n" .. SCRIPT .. "FAR2M_DROP_EOF\n"
  -- In the background: far stays usable, panels refresh on their own when files appear
  os.execute("( " .. cmd .. ") &")
end

return M
