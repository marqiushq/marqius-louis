# marqius-louis

The braille translator marqius uses on Linux and in Docker, as one small program.

marqius makes braille books: `marqius braille book.epub -o out/` lays a book out in braille and writes
the files embossers take. The braille itself comes from [liblouis](https://liblouis.io), the open
braille translator. On Linux, marqius is one static program, which cannot open a library while it
runs, so it starts marqius-louis and passes the text to it through a pipe. You never run
marqius-louis yourself.

## Get it

marqius fetches this by itself the first time braille is used on Linux; you only need this page to fetch it by hand.

1. Download the archive for your machine from this repository's Releases.
2. Unpack it beside the marqius program, or into `~/.marqius/braille/`:

   ```
   marqius-louis        the program, with liblouis inside it
   tables/              liblouis's braille tables
   LICENSE              this program's licence (MIT)
   LICENSE.liblouis     liblouis's licence (GNU LGPL 2.1 or later)
   ```

3. Check it:

   ```
   marqius-louis --version
   ```

   You see `marqius-louis 1.0.0 (liblouis 3.40.0, characters of 4 bytes)`.

marqius finds it beside itself, in `~/.marqius/braille/`, on your `PATH`, or where the
`MARQIUS_LOUIS_HELPER` variable names it.

Each release is built by this repository's GitHub workflow, with provenance. To check an archive
came from it:

```
gh attestation verify marqius-louis-1.0.0-linux-x86_64.tar.gz -R marqiushq/marqius-louis
```

## Build it yourself

```
./build.sh
```

You need a C compiler, `make`, `tar` and `curl`. The script fetches liblouis 3.40.0 from liblouis's
own release, checks it against the SHA-256 written in the script, builds it into the program, and
puts the result in `dist/`. For another liblouis release, give its checksum:

```
LIBLOUIS_SHA256=<its sha256> ./build.sh <version>
```

## Licences

- **This program's own source** (`marqius-louis.c`, `build.sh`): MIT. See `LICENSE`.
- **liblouis inside it:** GNU Lesser General Public License 2.1 or later. Its source is at
  https://github.com/liblouis/liblouis, the release `--version` names. Because this program's
  source is open, you can build it again against your own or a changed liblouis with `build.sh`:
  that is the right the LGPL gives you.
- **The braille tables:** each table names its licence in its first lines; most are under the
  LGPL 2.1 or later.
- **marqius** is a separate, proprietary program. It talks to marqius-louis through a pipe and
  carries no part of liblouis.

`marqius-louis --notices` prints these notices.
