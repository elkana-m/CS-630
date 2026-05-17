# Multithreaded word-frequency counter

## Virtual environment

From this project directory, create a venv and activate it:

```bash
python3 -m venv .venv
source .venv/bin/activate
```

On Windows (Command Prompt):

```bat
python -m venv .venv
.venv\Scripts\activate.bat
```

After activation, the shell prompt usually shows `(.venv)` and the `python` command points into that environment.

To leave the venv later once completed with running it:

```bash
deactivate
```


## How to run

With the venv activated:

```bash
python word_frequency_threads.py <input.txt> <N>
```

Example:

```bash
python word_frequency_threads.py input.txt 4
```
