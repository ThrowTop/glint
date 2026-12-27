---@meta
-- What extensions can call, for editors with the Lua language server. The launcher does not load this file.
-- Functions marked "waits" let the other extensions go on, and work only in a query or an action, not while init.lua
-- runs.

---@class launcher.Action One of `action`, `page` and `query`.
---@field title? string In `actions` only.
---@field action? fun()
---@field page? fun(query: string): launcher.Rows? Opens a page of its own, which this function answers.
---@field query? string Puts this into the field.
---@field keepOpen? boolean The panel stays, and asks again when the action has ended.
---@field symbol? string An SF Symbol of the launcher's symbols.txt.
---@field shortcut? string "ctrl+d", "ctrl+shift+enter", "f2"

---@class launcher.Preview
---@field file? string A file, shown as what it is.
---@field text? string
---@field code? boolean The text in a font with equal widths.

---@class launcher.Row: launcher.Action What the row itself says of an action is what Enter does.
---@field title string
---@field subtitle? string
---@field actionTitle? string What Enter does, in the list of actions; otherwise "Open".
---@field actions? launcher.Action[] More, on the right arrow. Without one in the row, Enter does the first.
---@field icon? string An image: a file in the extension's folder, a whole path or an https address.
---@field iconOf? string A file or program, shown with its own icon.
---@field symbol? string An SF Symbol of the launcher's symbols.txt, or an emoji, a number or a few capitals.
---@field color? string "#rrggbb", shown in place of the icon.
---@field accessory? string At the right end.
---@field progress? number 0 to 1
---@field selected? boolean This row is selected first.
---@field preview? string|launcher.Preview Beside the rows.
---@field file? string What the row is. It gives the row its icon, its preview, "Open", "Show in Folder", "Copy Path" and what
---the extensions can do with files.

---@class launcher.Rows Also just a list of rows.
---@field columns? integer 1 to 12: shows them as tiles, this many beside each other, with their icon, symbol or color large.
---@field [integer] launcher.Row

---@class launcher.Item Found by the search like a program.
---@field title string
---@field action fun()
---@field subtitle? string
---@field symbol? string
---@field iconOf? string
---@field words? string More words that find it.
---@field confirm? boolean Enter asks before it does it.

---@class launcher.About
---@field title? string
---@field subtitle? string
---@field symbol? string
---@field iconOf? string
---@field words? string More words that find it.

---@class launcher.File
---@field path string
---@field name? string Of `list` and `info` only.
---@field folder boolean
---@field size number Bytes; 0 for a folder.
---@field time number As os.time.

---@class launcher.Process
---@field id integer
---@field name string
---@field path string
---@field memory number Private bytes; 0 when Windows does not tell.

---@class launcher.Window
---@field id number
---@field title string
---@field program string Its path.
---@field minimized boolean

---@class launcher.ClipboardEntry With a text or an image.
---@field id string
---@field text? string
---@field image? string An image file.
---@field time number As os.time.

---@class launcher.Answer
---@field ok boolean The status is 200 to 299.
---@field status integer
---@field body string

---@class launcher.Call
---@field program string
---@field arguments? string[]
---@field input? string What it reads.
---@field folder? string Where it runs.
---@field line? fun(line: string) Gets each line as it is written; `output` stays empty then.

---@class launcher.Activity Shown on the empty panel until it is done; what is left out stays as it was.
---@field title? string
---@field text? string
---@field progress? number 0 to 1
---@field file? string What came of it, to open.
---@field failed? boolean
---@field gone? boolean It is not shown any more, for work whose end is seen anyway.

---@class launcher.Media
---@field app string Names the program for `controlMedia`.
---@field title string
---@field artist string
---@field album string
---@field picture? string An image file.
---@field playing boolean
---@field current boolean The one the media keys go to.
---@field position number Seconds.
---@field duration number Seconds; 0 when it is not known.

launcher = {}

---The extension's own folder.
---@type string
launcher.folder = ""

---The owner's data folder, with config.lua and their own extensions.
---@type string
launcher.dataFolder = ""

---What the owner's config.lua gives it: `launcher.extension("name", { ... })`. Empty otherwise.
---@type table
launcher.settings = {}

-- What it answers ----------------------------------------------------------------------------------------------------

---Answers "keyword ..." with rows. Nothing else is asked then.
---@param keyword string One word.
---@param about launcher.About How the search shows it.
---@param handler fun(query: string): launcher.Rows?
---@overload fun(keyword: string, handler: fun(query: string): launcher.Rows?)
function launcher.command(keyword, about, handler) end

---@param item launcher.Item
function launcher.item(item) end

---Sees everything that is typed and is not another extension's command.
---@param handler fun(query: string): launcher.Rows?
function launcher.query(handler) end

---Shows rows when nothing is typed, below the owner's own. Asked each time the launcher opens; it has to be quick, or
---the rows come late.
---@param handler fun(): launcher.Rows?
function launcher.home(handler) end

---Adds to the actions of every row that is a file or program: gets its path and whether it is a folder, and gives a row for
---each action.
---@param handler fun(path: string, folder: boolean): launcher.Rows?
function launcher.fileActions(handler) end

---The same for several files that were marked with Ctrl+Space.
---@param handler fun(paths: string[]): launcher.Rows?
function launcher.filesActions(handler) end

---Is called when something happens: the launcher has opened (after its first picture) or closed, or a program or an item was
---chosen, with its title. The launcher waits for none of them.
---@param event "open"|"close"|"choose"
---@param handler fun(title: string)
function launcher.on(event, handler) end

---Shows rows before the query has ended, in place of those shown before.
---@param rows launcher.Rows
function launcher.show(rows) end

---Tells how far an action is. It goes on while the launcher is closed, and the owner can stop it.
---@param activity launcher.Activity
function launcher.activity(activity) end

---A notification of Windows.
---@param title string
---@param text? string
function launcher.notify(title, text) end

---What all extensions offer: commands with their keyword, and items without one.
---@return { extension: string, keyword?: string, title: string, subtitle: string, symbol: string }[]
function launcher.commands() end

---Waits. The files selected in Explorer or a program like it, which was in front; empty when there are none. What was copied
---before is on the clipboard again afterwards, if it was text or files.
---@return string[]
function launcher.selectedFiles() end

---Opens the launcher with what can be done with these files.
---@param paths string[]
function launcher.showActions(paths) end

---Does what the item with this title does, of any extension, or opens the program with this name.
---@param title string
function launcher.start(title) end

---Changes a setting of the launcher as its settings window does; without a value it takes the change back. What config.lua
---says still counts before it.
---@param name "appearance"|"glass"|"tint"|"font"|"width"|"density"|"radius"|"highlight"|"results"|"preview"|"remember"|"display"
---@param value? string|number|boolean
function launcher.set(name, value) end

---A setting of the launcher as it is now, whoever gave it; nil for an empty one. Without a name all of them.
---@param name? "hotkey"|"appearance"|"glass"|"tint"|"font"|"width"|"density"|"radius"|"highlight"|"results"|"preview"|"remember"|"display"|"editor"
---@return any
function launcher.get(name) end

---Opens the settings window.
function launcher.openSettings() end

---Opens the launcher with this in the field.
---@param text string
function launcher.openWith(text) end

-- Files and programs --------------------------------------------------------------------------------------------------

---Opens a file, folder or address.
---@param target string
---@return boolean
function launcher.open(target) end

---Opens files or folders in the editor: the one of `editor` in `launcher.settings`, or else the program Windows opens .lua
---files with.
---@param paths string|string[]
---@param line? integer For one file.
---@param editor? string Another one, as "code".
function launcher.edit(paths, line, editor) end

---Selects a file in Explorer.
---@param path string
---@return boolean
function launcher.showFile(path) end

---Starts a program.
---@param program string
---@param arguments? string|string[] A list is quoted as programs expect it.
---@param hidden? boolean Without a window.
---@return boolean
function launcher.run(program, arguments, hidden) end

---The content of a file, with any path. nil and "missing" when there is none, or why it cannot be read.
---@param path string
---@return string?, string?
function launcher.readFile(path) end

---Replaces a file in one step, so a crash leaves the old one. False when that is not possible.
---@param path string
---@param content string
---@return boolean
function launcher.writeFile(path, content) end

---What a file or folder is; nil when there is none.
---@param path string
---@return launcher.File?
function launcher.info(path) end

---Makes a folder and those above it. True when it is there afterwards.
---@param path string
---@return boolean
function launcher.makeFolder(path) end

---Moves or renames a file or folder. False when something is there already.
---@param from string
---@param to string
---@return boolean
function launcher.move(from, to) end

---Puts a file or folder into the recycle bin; false where there is none.
---@param path string
---@return boolean
function launcher.recycle(path) end

---Waits. Asks an SQLite file, which is only read, also while another program uses it. The rows are tables by the names of
---the columns; nil and why when it cannot be asked.
---@param file string
---@param question string With "?1" and so on for the values.
---@param values? string[]
---@return table<string, string|number>[]?, string?
function launcher.database(file, question, values) end

---Waits. Runs a program without a window until it ends; nil and why when it does not start.
---@param call launcher.Call
---@return { code: integer, output: string, errors: string }?, string?
function launcher.execute(call) end

---What is in a folder; nil when it cannot be read.
---@param folder string
---@return launcher.File[]?
function launcher.list(folder) end

---Waits. Finds files and folders whose name has all the words, on all drives or in the folders.
---@param text string
---@param count? integer 50 when left out, 1000 at most.
---@param folders? string[]
---@return launcher.File[]
function launcher.findFiles(text, count, folders) end

---@param name "downloads"|"desktop"|"documents"|"pictures"|"videos"|"music"|"home"
---@return string?
function launcher.userFolder(name) end

---@return launcher.Process[]
function launcher.processes() end

---Ends a process if it still has this name.
---@param id integer
---@param name string
---@return boolean
function launcher.endProcess(id, name) end

---The open windows, the front one first.
---@return launcher.Window[]
function launcher.windows() end

---@param id number
---@return boolean
function launcher.showWindow(id) end

---@param id number
---@return boolean
function launcher.closeWindow(id) end

-- Clipboard ----------------------------------------------------------------------------------------------------------

---@param text string
---@return boolean
function launcher.copy(text) end

---Waits. Pastes what is on the clipboard, or this text, into the window the owner came from. Not with `keepOpen`.
---@param text? string
---@return boolean
function launcher.paste(text) end

---The text on it.
---@return string
function launcher.clipboard() end

---Waits. What Windows keeps (Win+V), the latest first; nil when that is off.
---@return launcher.ClipboardEntry[]?
function launcher.clipboardHistory() end

---@param id string
---@return boolean
function launcher.restoreClipboard(id) end

---@param id string
---@return boolean
function launcher.deleteClipboard(id) end

---Copies files as Explorer does.
---@param paths string[]
---@return boolean
function launcher.copyFiles(paths) end

---Waits. The picture on the clipboard, written to a file; nil when there is none.
---@return string?
function launcher.clipboardPicture() end

---Waits. The text selected in the window the owner came from; nil when there is none. Not with `keepOpen`.
---@return string?
function launcher.selectedText() end

-- Screen and media ----------------------------------------------------------------------------------------------------

---Waits for a click anywhere and gives the color there, "#rrggbb"; nil after Escape. Not with `keepOpen`.
---@return string?
function launcher.pickColor() end

---Waits until a part of the screen is chosen, as with Win+Shift+S. It is on the clipboard too. nil after Escape. Not with
---`keepOpen`.
---@return string? file
function launcher.captureRegion() end

---Waits. The text in a picture, line by line, read by Windows on this PC.
---@param file string
---@return string?
function launcher.textInPicture(file) end

---Waits. What programs play, as Windows shows it with its volume.
---@return launcher.Media[]
function launcher.media() end

---Waits.
---@param app string
---@param action "toggle"|"next"|"previous"|"stop"|"seek"
---@param seconds? number For "seek".
---@return boolean
function launcher.controlMedia(app, action, seconds) end

-- Web, time and data --------------------------------------------------------------------------------------------------

---Waits. nil and why when there is no answer.
---@param address string
---@param request? { method?: string, body?: string, headers?: table<string, string> }
---@return launcher.Answer?, string?
function launcher.fetch(address, request) end

---Waits.
---@param seconds number
function launcher.wait(seconds) end

---Reads JSON; nil when it is none.
---@param json string
---@return any
function launcher.decode(json) end

---Writes JSON.
---@param value any
---@return string
function launcher.encode(value) end

---The same with more to it: local json = require("json"). A json.lua of the extension's own comes before it.
---@class json
---@field null lightuserdata Written as null; also what decode can give for one.
---@field decode fun(text: string, null?: any): any, string? The value, or nil and where the text is wrong. null is what stands for a null, nil without it.
---@field encode fun(value: any, indent?: integer|string): string With an indent (spaces, or a text) every value has a line of its own.

---What `save` kept the last time; nil before that.
---@return any
function launcher.load() end

---Keeps a value, as JSON in the data folder.
---@param value any
---@return boolean
function launcher.save(value) end
