# Keyboard client

My part runs Nikita's CLI and types the text it sends back. Her CLI handles the
chord recognition. This client follows eduardo.md.

## Setup

Use Python 3.10 or newer.
From project folder, run:

```bash
python3 -m venv clients/eduardo/.venv
clients/eduardo/.venv/bin/python -m pip install -r clients/eduardo/requirements.txt
```

## Run and stop

Run these from the repo folder. They assume Nikita's CLI is available as
`chord-detect` in your terminal and the API is at `http://127.0.0.1:8080`.
If her executable is somewhere else, replace `chord-detect` with its path.

To preview the text in the terminal:

```bash
clients/eduardo/.venv/bin/python clients/eduardo/keyboard_client.py \
  --detector chord-detect --api http://127.0.0.1:8080
```

To actually type into an editor or search bar:

```bash
clients/eduardo/.venv/bin/python clients/eduardo/keyboard_client.py \
  --detector chord-detect --api http://127.0.0.1:8080 --type
```

You get 3 seconds to click inside the text field after starting typing mode.
Go back to the terminal and press **Ctrl-C** to stop. Otherwise it keeps checking.

To see the other options:

```bash
clients/eduardo/.venv/bin/python clients/eduardo/keyboard_client.py --help
```

## What it expects

- `0 Hello` types `Hello`. The number is the index, not a word ID.
- `NULL` means nothing new --> keeps checking
- A space reply has: an index, separator space, and actual typing space.

It starts with index `5`, then remembers the last index it typed. This is done so that repeated indices
can be skipped.

No spaces or Enter keys get added automatically. If detector or any typing fails --> stops and shows error

Restarting begins at `5`

Words and spaces both worked in a text editor

Local tests passed:
NULL, repeated indices, and rollover.

Still need to connect Nikita's real CLI.
