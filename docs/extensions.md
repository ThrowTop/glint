# Extensions

They replace Flow Launcher's plugins, are written in Lua and run by LuaJIT (`src/lua/extension_host.h`). What they can
call is in `extensions/glint.d.lua`, which also gives editors completion. Each one in `extensions` is an example: `kill`
for a list, `folders` for pages, `currency` for the web, `youtube` for work that goes on while the launcher is closed.

```lua
-- "greet name" says hello. The settings window shows this comment, up to an empty line.
glint.command("greet", { title = "Greet", symbol = "smiley" }, function(query)
    return {
        { title = "Hello " .. query, action = function() glint.copy("Hello " .. query) end },
    }
end)
```

- An extension is a folder with an `init.lua`, beside the launcher or in `extensions` in the data folder. One there
  replaces one of the same name that came with the launcher.
- The comment that `init.lua` begins with is its description in the settings: one or two short sentences that say what it does, not
  how. `[beam](https://github.com/ThrowTop/beam)` is a link there. After a line with only `--` come details for who reads the file.
- `glint.command` registers a keyword, which then answers alone once a space follows it; `glint.query` sees everything
  else that is typed; `glint.item` is found like a program.
- What needs a program that may not be there begins with `local missing = glint.missing("yt-dlp", "yt-dlp", "yt-dlp.yt-dlp")` and
  `if missing then return missing end`: a row then installs it with winget. `zoxide` is the example.
- `glint.fileActions` adds actions to every row that is a file, whoever made it. A row names its file in `file` and gets
  its icon, preview and the usual actions with it.
- `learn = true` in a row with a `file` remembers it when something is done with it, as programs are; `glint.findFiles` then gives it first.
- `glint.filesActions` does it for several files, marked with Ctrl+Space.
- `glint.home` gives rows for the empty panel. It is asked while the panel is open only, so its rows come a moment later.
- Everything is in the global table `glint`, which is there without a `require`. `glint.options` has what `config.lua` gives
  this extension with `glint.extension("name", { ... })`.
- `glint.option("gap", { title = "Gap", default = 0, min = 0, max = 40 })` makes a setting and gives its value. The settings
  window shows it when the extension's row is expanded, with the control that fits: switch, slider, menu, text, folder, file, color
  or button. What is changed there goes to `settings.lua`; `config.lua` counts before it.
- The owner can give a command another keyword, in the box beside the switch or with
  `glint.extension("currency", { keywords = { cc = "money" } })`. The extension does not notice. The window says when another one has it too.
- `print` and errors, with where they happened, are on the page Log of the settings window, as they come.
- Modify copies an extension that came with the launcher into the owner's folder, where it counts instead, and opens it in the editor; Revert
  puts the copy into the recycle bin.
- `preview = { text = "...", code = "lua" }` shows Lua with colors. When the preview opens by itself is a setting: for lists of files
  unless the owner chose otherwise. `preview = { text = "...", open = true }` asks for it, `preview = false` keeps a row from opening it, and `glint.extension("name", { preview = true })` or
  `false` in `config.lua` decides it for one extension.
- `preview = { facts = { { "Name", "Value" } }, open = false }` shows lines of your own below the icon and title. `open = false` leaves the
  preview closed until its key is pressed. `startup` is the example.
- `confirm = "What it does"` in an action asks once more. `info` is a line below the actions of a row. `glint.size` and `glint.age` write
  sizes and times, so they look the same everywhere.
- `glint.settings` are the launcher's own: reading a field gives what counts now, writing one changes it as the settings
  window does, and nil takes that back. `glint.settings = { width = 720 }` writes only what is in the table.
- An item or command can ask for a `key` in the panel and a `hotkey` everywhere. It gets them if they are free; the owner can
  change them on the settings' page Shortcuts, or in `config.lua` with `glint.key` and `glint.hotkey`.
- `glint.start` does what the launcher finds by a title, so an item in `config.lua` can do several things at once.
- `require("json")` is built in: our own reader and writer in C++ (`src/lua/json.cpp`), about 260 MB/s and 340 MB/s.
- `glint.on` is told when the launcher opens or closes and what is chosen, such as another look in the evening. Without
  such a function in any extension nothing is sent.
- `config.lua` can use all of these too, for what is not worth a folder of its own.
- They return rows as data. The launcher draws them, so they all look alike. With `columns` they are tiles, up to 12 beside
  each other; their pictures can be files or https addresses.
- `choices = { chosen = 1, { title = "RAM", action = ... }, { title = "CPU", action = ... } }` beside the rows of a list shows a control at
  the right of the field; Tab goes to the next one. The action only notes the choice; the list is then asked again.
  `local choices = glint.choices { "All", "Files", "Folders" }` makes one that notes it itself, in `choices.chosen`, and forgets it when the
  panel closes. `files` is the example.
- `again = true` in an action, for what is often done several times: Shift with its key does it too and the panel stays open. The rows stay
  as they are, and what was typed is selected, so typing goes on to the next. It is among the row's actions as "Paste and Stay
  Open". `glint.paste` works then too: the window the owner came from gets the keys for a moment. `symbols` is the example.
- `content = { text = "..." }` or `content = { image = "...", width = 533, height = 113 }` shows the thing itself in the row: up to 3
  lines of a text, or a picture, whole and at most 72 points high. `files = { ... }` gives the icon of files and says when
  they are gone. Such rows are as high as they need. Pictures are read only for rows
  in sight, so hundreds are fine. `clipboard` is the example.
- `tag = "adj"` is a small pill in place of the icon, for lists whose rows are of a few kinds. `define` is the example.
- An action does something, or opens a page: a list with a field of its own, on top of the one before.
- They run on one thread, and the window never waits for it. Each query and action is a coroutine: what waits (web, programs,
  files) lets the others go on. Programs show at once; an extension's rows come in below and never move the selected row.
  Only with `glint.query(handler, { files = true })` files (`file`) whose name begins like the query come above programs that
  match badly; those wait for them. `files` does it when its setting `below` is on; without such an extension nothing waits.
- Each query has a number. Typing on gives up the work for the older one, and rows for it are thrown away.
- Each extension has its own Lua state. All are loaded in the background at the start, because running `init.lua` is what
  tells the keywords. One that fails is reported and the others work.
- `ext` lists them all, makes a new one, installs from GitHub, updates and removes; `lua` tries out a line; `?` lists every command.
- After a change to a file they are loaded again on the next opening, and after a change in the settings at once. If one of them
  is still doing something, such as a download, that waits until it is done.
- `glint.pill(handler, { every = 1 })` shows a pill above the panel all the time: picture, title, buttons. It is asked on opening, after its
  buttons and every so many seconds, never while the panel is closed. The one of the opening before is shown until it has answered, so it is
  there at once; `expires` says until when that is right. `media` is the example. Three pills at most, those of activities included.
- What `glint.activity` tells shows as a pill above the panel, with its progress and a button that stops it. Opened, it shows `details`; `open = true` opens it at once, best with `keepOpen` in the item. Its `copy` is a text
  such as a link, which Enter copies. `beam` is an example: a program that writes a line of JSON for each step. A click opens it;
  Ctrl+T lists them all.
- Nothing runs while the launcher is closed, except an action that the owner started and that is not done, and the recording of
  what is copied, which only `clipboard` asks for (`glint.recordClipboard`).
- Limits: 5 s of Lua to load, 1 s to answer and 10 s for an action, each time without waiting. LuaJIT is built with
  `LUAJIT_ENABLE_CHECKHOOK`, so they also stop loops it has compiled. Nothing can stop a C function called through FFI; the
  others then wait for it.
- The hook for these limits makes LuaJIT leave compiled code at each turn of a loop, a hundred times slower. A loop over megabytes that
  surely ends by itself can call `debug.sethook()` first, as `define` does; the next query or action has its limit again.
- Extensions are trusted like programs: LuaJIT's FFI can call anything in Windows. The launcher is not elevated, so
  neither are they.
- What is typed goes to a web service only for a command that says so; the row "Search Google" sends nothing until Enter.
