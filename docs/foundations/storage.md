# Storage

Where an ESP32-S3 touchscreen device keeps what must outlive a restart, and how to read and write it without
stalling the screen or losing data. There are two kinds of storage: NVS, a small key-value store in a flash partition
for settings, and files, on a FAT volume in a flash partition or on a micro SD card, for caches, larger data and
anything a person might copy off the device. These rules cover which goes where, a worker task for file I/O, choosing
and losing the micro SD card, safe writes, caches, large downloads, format versions, backups and secrets. Memory for
file buffers is covered in [memory.md](memory.md); secrets in general in [security.md](security.md).

## Rules

### Keep settings in NVS and everything else in files

Use NVS for small values that change rarely: settings, a login, a counter. Give each feature its own namespace, named
after the feature. NVS limits namespace and key names to 15 characters, so plan short, readable keys and write them
down in one table with their meaning and default. Put anything large, numerous or growing (cached images, server data,
lists, history) in files, and keep fonts and other fixed data in the firmware or a partition of their own.

**Why:** NVS is built for many small entries and writes each one atomically; it is a poor home for large values and
has no folders or file sizes. Files can be streamed, listed, deleted in bulk and copied off a card.

**Mistake it prevents:** a growing list stored as one big NVS value that eventually fails to write, or settings
scattered over files where a half-written one loses them.

### Write NVS only when a value changed, and never rebuild it from RAM

Read a key before writing it and skip the write when the value is the same. Write each key on its own, so a failed
write leaves the old value in place, and carry on with the new value in memory when a write fails. Move settings
from an old key to a new one by writing and reading back the new key before erasing the old. Never erase a namespace
or the whole partition and write it back from memory.

**Why:** NVS wears its flash with every write, and a single-key write is atomic: the old value or the new one, never
neither. Erasing and rewriting many keys at once has no such guarantee.

**Mistake it prevents:** settings lost to a power cut in the middle of a rewrite, or flash wear from a setting written
again on every tick.

### Run every file read and write on one storage worker task

Give file I/O its own task with a queue: callers post a job, the worker runs jobs in order, and results go back to the
UI loop as a posted job. Nothing on the UI loop or the UI library's task opens a file. Give the worker a lower priority
than the network and UI tasks, a stack in internal RAM (it touches flash), and free whatever a job captured as soon as
it finishes. Do heavy parsing of stored data there too, or in small steps.

**Why:** a micro SD card or flash write can take tens or hundreds of milliseconds, and the UI loop usually holds the
UI library's lock while it runs a job. Any file call there freezes animations for that long.

**Mistake it prevents:** a visible stall at boot or on every save, because a file was read or a big structure was
built on the loop that draws the screen.

### Choose the volume at boot, and fall back to flash when the card goes

Decide once, in the storage worker's first job, where files go: the micro SD card when one answers, else a FAT
partition in flash. When a card read or write fails later, ask the card whether it still answers (one status command);
if it does not, unmount it, mount the flash partition and use that until the next start. Let a store that only makes
sense on the card (files a person edits, backups) refuse to work without one, and let everything else keep working
on flash. Without any volume, reads answer "not found" and the device still runs.

**Why:** cards are pulled, fail or are never inserted, and many boards have no card-detect pin. The device has to
keep working with whatever storage is left.

**Mistake it prevents:** every cached image and setting failing after the card is pulled, or a cache written to flash
partitions nobody can reach when the file was meant for a person to edit.

### Never format a card unless the user asks for it

Format a micro SD card only when it has no file system the firmware can read, and only after asking on the screen. A
card whose file system is damaged, or whose mount fails for any other reason, is reported and left alone; files go to
flash meanwhile. Make the formatting code name the card's own drive, so it can never reach the flash partition. Say
which file systems you support (FAT, not exFAT, unless you add it), so the screen can explain why a card is not used.

**Why:** the card often holds the user's own files, and a mount error after a power cut or one bad read is not proof
the card is empty.

**Mistake it prevents:** a whole card erased, the user's files with it, because any mount error was treated as a card
without a file system, or every exFAT card reformatted without a question.

### Move file data through a small internal DMA buffer

When the card is on SPI with DMA, read and write through a small DMA-capable buffer in internal RAM (a few kilobytes),
copying to and from the big buffer in PSRAM, instead of pointing the file call at PSRAM. Allocate it for the job and
free it before the next large step, and fall back to the slow path when internal RAM is short. If the card shares its
SPI pins with the display controller's setup bus, start the card's bus only after the panel's init has released them
(see [hardware-bringup.md](hardware-bringup.md)).

**Why:** the SD driver moves a buffer that DMA cannot reach one 512-byte sector per command, but a DMA-capable buffer
many sectors at a time.

**Mistake it prevents:** cached images that load several times slower than the card can deliver.

### Write every file through a temporary file and a rename

Write the new content to a temporary file, close it, check every write and the close, and only then rename it over the
real name. FAT's rename does not replace an existing file, so delete the old file just before the rename, and on read
treat a leftover temporary file as the newest copy when the real one is missing. Delete a file whose size is
impossible (empty, or over its cap) when you read it. Keep names within 8.3 characters if long file names are off.

**Why:** a power cut or a full volume can stop a write anywhere. With a rename, the reader sees the old file or the
whole new one, never half of one.

**Mistake it prevents:** a corrupt image or settings file after a power cut, read back as garbage on every start.

### Give every cache a size limit, an index and eviction

Set each cache's limit from the volume (a share of the card, or the flash partition less a margin) and check it on
every write. Keep a small index of entries with a recency number, loaded once into PSRAM, updated in memory on each
hit, appended to on each new entry and rewritten whole only after a clean-up or at a long interval. Past the limit,
delete the least recently used entries in one go down to a lower mark, so clean-ups are rare. Let an entry be pinned
(the one shown at start). Rebuild the index from the files when it is missing or damaged. Spread many files over a few
folders so finding one stays quick on FAT.

**Why:** a cache without a limit fills the card or the partition, and then every other write fails. An index avoids
listing thousands of files to find the oldest, and writing it rarely avoids wear.

**Mistake it prevents:** a full volume that silently stops all caching and saving, or a clean-up that scans every file
on each write.

### Put a format version in every cache key

Build each cache key from the source's identity plus a version string for the stored format and quality, and change
the version whenever what you store changes (a better decode, another encoding). Old entries then miss, get fetched
again and age out through normal eviction; nothing has to clear the cache. When an entry can be stored in a lesser form
for lack of memory, mark full-quality entries, and treat unmarked ones as lesser, so they are replaced when memory
allows.

**Why:** a cache outlives many firmware versions. Without a version in the key, an improvement in decoding never
reaches images already cached.

**Mistake it prevents:** blurry or wrong cached images kept for good after the bug that made them was fixed.

### Spool large downloads to the card instead of holding them in RAM

When a download is larger than you want in PSRAM, or must be read more than once (a progressive image decoded in
strips), write it to a temporary file on the card as it arrives, through the small DMA buffer, and decode it from
there. Delete the file when the decode ends, whatever the outcome, and store only the finished result in the cache.
Without a card, cap what is held in memory and fall back to a lesser result.

**Why:** a card holds any size, while PSRAM holds only a few large buffers at once. Reading from the card again costs
time, not memory.

**Mistake it prevents:** large sources decoded at a low quality, or refused, because the whole file had to sit in
PSRAM next to its decode.

### Version every stored format and refuse what you cannot read

Give every structured file and structured NVS value a format name and version. A reader accepts its own version and
older ones it knows, reads old names for renamed values as the new ones, and refuses a newer or unknown version as a
whole: never half-read it, never overwrite it, and say why. Damaged data fails a check (a hash, a parse) and is treated
as missing, so the feature starts clean.

**Why:** a board may be flashed back to an older firmware, and a backup may come from a newer one. Half-reading a file
written by different code produces settings no version ever wrote.

**Mistake it prevents:** a restore or a downgrade that silently scrambles settings, or a damaged file that crashes
every start.

### Back up settings to the card, without secrets, and restore exactly

Write the settings to a file on the card on a schedule and on request, only when they changed since the last backup,
keeping the last few. Use a format any computer can open (JSON, in a plain zip when there is more than one file). Leave
out every secret and every encrypted value. A restore writes the file's settings exactly (a setting the file lacks goes
back to its default within the namespaces the file covers), leaves secrets as they are, refuses a newer format, and
restarts the device so every feature reads the restored values.

**Why:** settings take a long time to enter on a small touchscreen, and a card is the one place a person can keep a
copy. A backup with secrets in it turns the card into a key to the network.

**Mistake it prevents:** losing an evening's setup to a flash erase, or a Wi-Fi password in plain text on a card that
travels between devices.

### Never keep a secret in a plain file, and know what NVS leaves behind

Keep passwords and tokens out of files, logs and caches entirely; store them in NVS, sealed by a key the device does
not keep (or by NVS encryption, if you accept its eFuse cost). Keep the non-secret parts (a network name, a server URL,
a username) in separate plain keys, so erasing secrets keeps everything else. Strip tokens from anything you store,
such as a URL kept to compare or reload later. Remember that NVS only marks erased or overwritten entries: the old
value stays readable in a flash dump until its page is reused.

**Why:** a micro SD card and a flash dump are both easy to read with free tools. Erasing a key is not the same as
wiping it.

**Mistake it prevents:** a token found in a cached file name or a stored URL, or an "erased" password still present in
a flash dump.
