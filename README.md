# Cantata with folder artwork

This fork of [nullobsi/cantata](https://github.com/nullobsi/cantata) adds album
artwork to the MPD server folder tree. It keeps your directory names and nesting,
including collections with one subfolder per album.

**[Download for Windows x64](https://github.com/OZazello/cantata/releases/latest)**

Extract the entire ZIP, close any running instance of Cantata and launch
`cantata.exe` from the extracted folder. This build uses your existing Cantata
settings. You can also [build from source](INSTALL).

## Server Folders

The same sample collection at two sizes. The parent folder combines four
album covers, while **Unsorted** shows the fallback icon.

| 48 px · default | 96 px |
| :--- | :--- |
| ![Compact folder tree with four albums and a collection preview](screenshots/folder-tree-48.png) | ![Large album thumbnails and the four-tile parent cover](screenshots/folder-tree-96.png) |

## Using folder artwork

Open **Folders → Server Folders** and choose the simple or detailed tree.
**Show Folder Covers** is on by default. Use **Cover Size** to select 24, 32,
48, 64, 96 or 128 px. The default is 48 px. The basic tree hides icons.

The client asks MPD for a separate cover first, then checks embedded pictures.
A dedicated folder cover takes priority. Otherwise, up to four distinct images
form a preview in reading order. A folder with no artwork keeps a folder icon
at the selected size. No shared drive or changes to music files are required.

To limit server traffic, the client samples up to 16 tracks and 12 immediate
subfolders in MPD response order. It checks up to two tracks per subfolder
and uses at most one picture from each. Images outside this sample may be
missed. The in-memory cache holds up to 512 results, including misses.
The server must support `albumart` for this feature and `readpicture` for
embedded images.

## Folder thumbnail cache

Cantata saves 128 × 128 JPEG previews, including collages, as you browse.
Each server, connection profile and partition has its own disk cache. Changing
the display size reuses the same previews. Folder listings still come from MPD.
Confirmed missing covers are remembered for 24 hours. Connection failures
are retried and do not create persistent entries.

**Update This Folder** keeps cached previews when the MPD listing is
unchanged. The first successful listing after connecting establishes a
baseline. If a later listing changes, Cantata refreshes that folder's
preview and parent collages without expiring its entire subtree.

**Force Rescan This Folder** also expires the selected subtree's previews.
Use Shift and rescan the album folder if you replaced only the cover image
or if MPD did not report a metadata change. Visible previews reload on demand.
Use **Settings → Cache → Folder Thumbnails** to check disk usage or clear the
cache across connections.

To remove old previews after deleting or renaming an album, update its parent.
Cantata compares successful directory listings with the previous list of
hashed child paths. It removes missing folders and their indexed descendants.
Unopened subfolders are checked when next listed. A failed listing does not
count as an empty folder. Previews from versions before folders.6 that were
already orphaned cannot be matched to a parent.

**Settings → Cache** has two independent limits, both off by default.
Set the number of unused days or the maximum thumbnail size in MiB across
all connections. Set either field to zero to turn it off. Background cleanup
runs after saving settings, on startup, daily and shortly after new thumbnails
are saved. It removes expired previews first, then the least recently used
ones. The size limit excludes the small directory indexes and revision markers.

## Updating one folder

In **Folders → Server Folders**, right-click one directory. **Update This Folder**
checks for new, changed and deleted tracks. Hold **Shift** while the menu is
open to switch to **Force Rescan This Folder**, which also rereads unchanged
files. Both include subdirectories. To discover a new album, update its parent
folder. These commands require MPD and are disabled on Mopidy.

Cantata updates the loaded part of the scanned branch in place and refreshes
artwork on demand, including parent collages. Unrelated folders keep their
cached artwork. A separate full database update can still reload the tree.

## Opening server folders locally

**Open In File Manager** uses a saved local library root for the connection,
then tries the configured music directory and the storage path reported by MPD.
On Windows, Cantata asks before accessing an SMB share suggested by MPD.
It remembers the approved share for that connection. If no path works,
choose the local root of the music library when prompted. For example, if
the server lists `Artist/Album` and Windows sees `M:\Artist\Album`, choose
`M:\`. Cantata saves this mapping separately from the server music directory.

## Fork releases

Tags follow `vX.Y.Z-folders.N`. X.Y.Z tracks the upstream version. Increment
N for each release and restart at 1 when the upstream version changes.
Use the same version without the leading v in About, `--version` and the ZIP
filename. Keep the numeric settings version unchanged.

## Testing this fork

With CMake and Qt 6 Gui and Test installed, run the image layout tests without
an MPD server from the repository root.

```sh
cmake -S tests/folderartwork -B build-artwork
cmake --build build-artwork --config Release
ctest --test-dir build-artwork -C Release --output-on-failure
```

For a manual check, try a folder with a dedicated cover, a collection of four
albums, and a folder with no artwork. Change sizes in both tree views and
restart Cantata to check that the selection persists.

## Upstream project

Cantata continues the archived [CDrummond/cantata](https://github.com/CDrummond/cantata)
and includes work from [fenuks/cantata](https://github.com/fenuks/cantata)
and the Qt6 PR. The screenshot below shows the upstream interface.

![ScreenShot](screenshots/mainwindow.png)


A graphical (Qt6) client for MPD, supporting the following features:

  1. Supports Linux, macOS, Windows, and Haiku. 
  2. Multiple MPD collections.
  3. Highly customisable layout.
  4. Songs (optionally) grouped by album in play queue.
  5. Context view to show artist, album, and song information of current track.
  6. Simple tag editor.
  7. File organizer - use tags to organize files and folders.
  8. Ability to calculate ReplyGain tags. (Linux only, and if relevant libraries installed)
  9. Dynamic playlists.
 10. Smart Playlists.
 11. Online services; Jamendo, Magnatune, SoundCloud, and Podcasts.
 12. Radio stream support - with the ability to search for streams via TuneIn, ShoutCast, or Dirble.
 13. USB-Mass-Storage and MTP device support. (Linux only, and if relevant libraries installed)
 14. Audio CD ripping and playback. (Linux only, and if relevant libraries installed)
 15. Playback of non-MPD songs - via simple in-built HTTP server.
 16. MPRISv2 DBUS interface.
 17. Ratings support.
 18. "Partitions" support.

Cantata started off as a fork of QtMPC, however, the code (and user interface) is now *very* different to that of QtMPC.
For more detailed information, please refer to the main [README](https://raw.githubusercontent.com/nullobsi/cantata/master/README)
