-- Where the projects are, for all commands here.
return glint.option("folders", { title = "Folders", about = "Each folder in them is a project",
    default = { "C:/custom/code", os.getenv("USERPROFILE") .. "/source/repos" } })
