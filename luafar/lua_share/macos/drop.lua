-- macos/drop.lua
-- far2m-mac: files dragged from Finder onto a far2m panel, or pasted with Cmd+V.
-- Called through a macro posted by far/src/macos/FinderIntegration.cpp:
--   require("macos.drop").Drop({ "/path/a", "/path/b" }, column, row)
--   require("macos.drop").Paste({ "/path/a", "/path/b" }, "copy" or "move")
-- Drop asks Copy / Move / Cancel; both check name collisions, then let Finder
-- do the work in the background (its own progress window for long copies).

local F = far.Flags
local band = bit64.band

local M = {}

-- Messages by far's interface language (FARLANG), English as fallback

local Lang = {
  English = {
    Title       = "Drop from Finder",
    PasteTitle  = "Paste files",
    NotPanels   = "Drop files on a file panel",
    NotFS       = "Files can be dropped only on a file system panel",
    Items       = "Items: %d",
    To          = "to",
    Buttons     = "&Copy;&Move;Cancel",
    Exist       = "Already exist in %s:",
    InTotal     = "... (%d in total)",
    ExistBtns   = "&Replace;&Skip;Cancel",
    CopyFailed  = "far2mac: copying failed",
    MoveFailed  = "far2mac: moving failed",
  },
  Russian = {
    Title       = "Перенос из Finder",
    PasteTitle  = "Вставка файлов",
    NotPanels   = "Перетаскивайте файлы на файловую панель",
    NotFS       = "Файлы можно перетаскивать только на панель файловой системы",
    Items       = "Объектов: %d",
    To          = "в",
    Buttons     = "&Копировать;&Переместить;Отмена",
    Exist       = "Уже есть в %s:",
    InTotal     = "... (всего %d)",
    ExistBtns   = "&Заменить;&Пропустить;Отмена",
    CopyFailed  = "far2mac: не удалось скопировать",
    MoveFailed  = "far2mac: не удалось переместить",
  },
}

local function Msg()
  return Lang[win.GetEnv("FARLANG")] or Lang.English
end

local function basename(path)
  return path:match("([^/]+)/*$") or path
end

local function exists(path)
  return win.GetFileAttr(path) ~= nil
end

local function shquote(s)
  return "'" .. s:gsub("'", [['\'']]) .. "'"
end

-- AppleScript run by osascript: argv = op, replacing, error title, dest, sources...
local SCRIPT = [[
on run argv
  set op to item 1 of argv
  set replacingItems to (item 2 of argv is "yes")
  set errTitle to item 3 of argv
  set dest to (POSIX file (item 4 of argv)) as alias
  set srcs to {}
  repeat with i from 5 to count of argv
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
    display alert errTitle message errMsg as warning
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

-- files into the panel under (column, row), or the active one.
-- op: "copy"/"move", or nil to ask; title: of the dialogs
local function Transfer(files, column, row, op, title)
  if #files == 0 then return end
  local L = Msg()
  if not Area.Shell then
    far.Message(L.NotPanels, "far2mac", nil, "w")
    return
  end

  local dest = TargetPanel(column, row)
  if not dest then
    far.Message(L.NotFS, "far2mac", nil, "w")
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

  if not op then
    local what = #sources == 1 and ('"' .. basename(sources[1]) .. '"') or L.Items:format(#sources)
    local choice = far.Message(what .. "\n" .. L.To .. "\n" .. dest, title, L.Buttons)
    if choice ~= 1 and choice ~= 2 then return end
    op = choice == 2 and "move" or "copy"
  end

  local replacing = "no"
  if #collisions > 0 then
    local list = table.concat(collisions, "\n", 1, math.min(#collisions, 8))
    if #collisions > 8 then list = list .. "\n" .. L.InTotal:format(#collisions) end
    local c = far.Message(L.Exist:format(dest) .. "\n" .. list, title, L.ExistBtns, "w")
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

  local args = { "osascript", "-", op, replacing,
    shquote(op == "move" and L.MoveFailed or L.CopyFailed), shquote(dest) }
  for _, src in ipairs(sources) do args[#args + 1] = shquote(src) end
  local cmd = table.concat(args, " ") .. " >/dev/null 2>&1 <<'FAR2M_DROP_EOF'\n" .. SCRIPT .. "FAR2M_DROP_EOF\n"
  -- In the background: far stays usable, panels refresh on their own when files appear
  os.execute("( " .. cmd .. ") &")
end

-- Files dragged from Finder onto the console cell (column, row): asks Copy/Move
function M.Drop(files, column, row)
  Transfer(files, column, row, nil, Msg().Title)
end

-- Cmd+V (op "copy") / Cmd+Option+V (op "move") of files on the pasteboard
-- into the active panel, without asking, as in Finder
function M.Paste(files, op)
  Transfer(files, -1, -1, op, Msg().PasteTitle)
end

return M
