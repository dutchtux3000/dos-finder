# Search

Choose **DF > Search** to find files and folders.
Search keeps a result list so you can open a match or locate its parent
folder without losing the other matches.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Return in a search field | Start the search. |
| Return in the results | Open the selected result. |

See [General Shortcuts](shortcuts.md) for shared keys.

## Building a search
**Find filename** is case insensitive. Without wildcards it matches a
substring: NOTE finds NOTE.TXT and MYNOTES.TXT. With wildcards, the pattern
matches the whole name: ***.TXT** finds names ending in .TXT, and **?**
stands for one character.

**Location** is the logical drive and folder to search, for example
C:/DOCUMENTS. Its folder button opens [Choose a folder](pickdir.md).
Finder searches that folder and its descendants. The current folder is
the usual starting location; otherwise Finder uses an available folder
window or its installation drive.

**Search in text** looks for a case-insensitive substring of file contents.
It reads files, so it can be slower than a name-only search. A folder can
match by name, but does not match a text-content condition. When both name
and content are filled in, a file must satisfy both. At least one of these
two conditions is required.

## Examples
- To list text files, enter ***.TXT** as the filename pattern.
- To find letters mentioning a name, set Location to their folder and put
  the name in Search in text.
- To search inside a zip, choose that archive as Location. A zip found
  during an ordinary directory search is matched as an archive file;
  its entries are not automatically searched.

## Results and cancellation
Start the search and watch the progress count. The count refreshes about
twice a second. Moving black lines on the light-gray bar indicate that
Finder is still discovering files; the current path appears below the
count in a thinner font. Cancel stops the walk and
keeps the matches already found. Results appear during the search. Click
a column header to sort; choose it again to reverse the order. The
underlined header marks the active column. Its arrow points up for
ascending and down for descending.
Name order reads digits as numbers, so 2 comes before 10.
The list holds up to 2,048 matches. Result storage grows as matches are
found and is released when Search closes. If memory runs out, the matches
already found remain available.

Double-click a result or choose **File > Open** to open it. **Locate**
opens the containing [folder](folder.md) and selects the matching item.
**File > Get Info** opens [Info](info.md). With no result selected, Locate
is unavailable. A selected folder is located in its parent folder.

Search may read removable media when its Location is on that drive.
A playing sound file pauses for the walk and resumes afterward; an audio
CD keeps playing. Close Search with its close box.
