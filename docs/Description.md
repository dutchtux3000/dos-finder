# DOS based application that looks like the classic Mac finder.

I want to have a graphical interface like finder in MS-Dos.
I attached screenshots in the docs/references/ui for how I want have it look.

It should be run in the Dos 32-bit mode.
I want the code be written in C and use the DGJJP (https://www.delorie.com/djgpp/) compiler for this.

If possible I want to have the compile be self contained in the project.

For the graphics library I want to use MGRX tha can be found here: https://www.fgrim.com/mgrx/zfiles/mgrx151.tar.gz


## How to have it build:
### Step 1 - Bootstrap everything
Make it compile in Linux and load the mgrx library and show something

## Step 2 - UI library
Make UI like shown in the references images, it should show basic menubar, desktop icons and a window

## Step 3 - File management
Make it so it actually can use as file manager so you can do the following actions:
- Open Folder/Drive
- Create folders
- Copy 1 or more Files/folders
- Move 1 or more files/folders
- Delete 1 or more files/folders

When doing actions like copy/Move/delete there should be progress window show how far it is.

## Step 4 - File viewer/Editor
The user should the be able to view and edit files.

Now only make alle the necessary files to plan this all out. No need generated code or have something buildable. 
Just make the documentation so that it can be build later.

Do not stop until every documentation is created like described above.





No setup libraries:
mgrx can be downloaded here: 
You can disabled libJPEG and Zlib for now.
Do not stop until the appliication compiles and UI can be sown.