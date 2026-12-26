---@meta
-- What extensions can call, for editors with the Lua language server. The launcher does not load this file.

---@class launcher.Action
---@field title string
---@field action fun()

---@class launcher.Row
---@field title string
---@field subtitle? string
---@field icon? string An image file in the extension's folder.
---@field action? fun() What Enter does.
---@field actions? launcher.Action[] More, on the right arrow. Without `action`, Enter does the first.

---@class launcher.Process
---@field id integer
---@field name string
---@field memory number Private bytes; 0 when Windows does not tell.

launcher = {}

---The extension's own folder.
---@type string
launcher.folder = ""

---Answers "keyword ..." with rows. Nothing else is asked then.
---@param keyword string One word.
---@param handler fun(query: string): launcher.Row[]?
function launcher.command(keyword, handler) end

---Sees everything that is typed and is not another extension's command.
---@param handler fun(query: string): launcher.Row[]?
function launcher.query(handler) end

---Opens a file, folder or address.
---@param target string
---@return boolean
function launcher.open(target) end

---Starts a program.
---@param program string
---@param arguments? string
---@param hidden? boolean Without a window.
---@return boolean
function launcher.run(program, arguments, hidden) end

---@param text string
---@return boolean
function launcher.copy(text) end

---@return launcher.Process[]
function launcher.processes() end

---Ends a process if it still has this name.
---@param id integer
---@param name string
---@return boolean
function launcher.endProcess(id, name) end
