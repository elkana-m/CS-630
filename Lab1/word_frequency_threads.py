from __future__ import annotations

import re
import sys
import threading
from collections import Counter
from pathlib import Path


def tokenize_words(text: str) -> list[str]:
    """Lowercase and extract word tokens; punctuation is stripped at token boundaries."""
    lowered = text.lower()
    return re.findall(r"[a-z0-9']+", lowered)


def split_word_list_into_n_segments(words: list[str], n: int) -> list[list[str]]:
    """Split words into n contiguous segments with lengths as equal as possible."""
    if n < 1:
        raise ValueError("n must be at least 1")
    total = len(words)
    base, rem = divmod(total, n)
    segments: list[list[str]] = []
    start = 0
    for i in range(n):
        length = base + (1 if i < rem else 0)
        end = start + length
        segments.append(words[start:end])
        start = end
    return segments


def count_segment(
    thread_num: int,
    segment: list[str],
    results: list[Counter[str] | None],
    print_lock: threading.Lock,
) -> None:
    """Worker: count words in this segment only, print, store intermediate Counter.

    Each thread writes only to results[thread_num - 1], so no lock is needed for
    that list slot (disjoint indices). A lock serializes prints so output stays readable.
    """
    local = Counter(segment)
    idx = thread_num - 1
    with print_lock:
        print(f"Thread {thread_num} intermediate word-frequency count: {dict(local)}")
    results[idx] = local


def main() -> None:
    if len(sys.argv) != 3:
        print(
            "Usage: python word_frequency_threads.py <input_file> <N>",
            file=sys.stderr,
        )
        sys.exit(1)

    input_path = Path(sys.argv[1])
    try:
        n = int(sys.argv[2])
    except ValueError:
        print("Error: N must be an integer.", file=sys.stderr)
        sys.exit(1)

    if n < 1:
        print("Error: N must be at least 1.", file=sys.stderr)
        sys.exit(1)

    if not input_path.is_file():
        print(f"Error: file does not exist: {input_path}", file=sys.stderr)
        sys.exit(1)

    # Replace undecodable bytes so reading never aborts on odd encodings.
    text = input_path.read_text(encoding="utf-8", errors="replace")

    # Tokenize on the main thread once so segments are whole words, never split mid-token.
    words = tokenize_words(text)
    segments = split_word_list_into_n_segments(words, n)

    # One slot per thread; each thread fills only its own index (no data race on results).
    results: list[Counter[str] | None] = [None] * n
    print_lock = threading.Lock()

    threads: list[threading.Thread] = []
    for i in range(n):
        t = threading.Thread(
            target=count_segment,
            args=(i + 1, segments[i], results, print_lock),
            daemon=False,
        )
        threads.append(t)
        t.start()

    # Main must wait for all workers before merging (join ensures results are complete).
    for t in threads:
        t.join()

    final: Counter[str] = Counter()
    for c in results:
        if c is not None:
            final.update(c)

    print(f"Final consolidated word-frequency count: {dict(final)}")


if __name__ == "__main__":
    main()
