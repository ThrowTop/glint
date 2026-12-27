"""Makes the word list of the extension `define` (extensions/define/*.txt). Needs only Python.

Where the downloads are, each in an empty folder of its own; they are read, never run:
  https://github.com/globalwordnet/english-wordnet/releases  english-wordnet-2026-json.zip
  http://storage.googleapis.com/books/ngrams/books/20200217/eng-fiction/1-00000-of-00001.gz  (940 MB)

  python -I make.py count 1-00000-of-00001.gz english-wordnet-2026-json.zip counts.txt   some minutes
  python -I make.py write english-wordnet-2026-json.zip counts.txt ../../extensions/define

words.txt     each word in small letters, the most frequent first
senses.txt    in the same order: how it is written where that differs, then for each type, the usual one first, a letter
              and the lines in meanings.txt
meanings.txt  the meaning, the lines in words.txt of the words with this meaning, and examples
forms.txt     irregular forms with the line of their word in words.txt and its type
Fields are separated by tabs, and lines are counted from 1.
"""
import collections
import gzip
import json
import pathlib
import re
import sys
import unicodedata
import zipfile

TYPES = {"n": "n", "v": "v", "a": "a", "s": "a", "r": "r",
         "pron": "p", "det": "d", "prep": "e", "conj": "c", "int": "i"}
# Which of Google's tags count for a type. It has none for "because", which it calls ADP.
TAGS = {"n": ("NOUN",), "v": ("VERB",), "a": ("ADJ", "NUM"), "r": ("ADV",), "p": ("PRON",), "d": ("DET",),
        "e": ("ADP", "PRT"), "c": ("CONJ", "ADP"), "i": ("X",)}
SINCE = 1980


def fold(word):
    plain = unicodedata.normalize("NFD", word.replace("\u2019", "'"))
    return "".join(c for c in plain if not unicodedata.combining(c)).lower()


def clean(text):
    return " ".join(str(text).split())


def wordnet(file):
    entries, synsets = {}, {}
    with zipfile.ZipFile(file) as archive:
        for name in archive.namelist():
            base = name.rsplit("/", 1)[-1]
            if base.endswith(".json") and base != "frames.json":
                (entries if base.startswith("entries-") else synsets).update(json.loads(archive.read(name)))
    return entries, synsets


def small_words():
    for line in (pathlib.Path(__file__).parent / "small-words.txt").read_text("utf-8").splitlines():
        if line and not line.startswith("#"):
            word, kind, meanings = line.split("\t")
            found = []
            for meaning in meanings.split(" | "):
                text, example = re.fullmatch(r'(.*); "([^"]*)"', meaning).groups()
                found.append((text, [example]))
            yield "I" if word == "i" else word, TYPES[kind], found


def count(ngrams, archive, out):
    wanted = {part for word in wordnet(archive)[0] for part in re.split(r"[ -]", fold(word))}
    wanted |= {fold(word) for word, _, _ in small_words()}
    wanted.discard("")
    counts = collections.Counter()
    with gzip.open(ngrams, "rb") as lines:
        for line in lines:
            end = line.find(b"\t")
            word, _, tag = line[:end].partition(b"_")
            word = word.decode("utf-8").lower()
            if word not in wanted:
                continue
            total = 0
            for year in reversed(line[end + 1:].split(b"\t")):
                when, number, _ = year.split(b",")
                if int(when) < SINCE:
                    break
                total += int(number)
            counts[word, tag.decode("ascii")] += total
    with open(out, "w", encoding="utf-8", newline="\n") as file:
        for (word, tag), number in sorted(counts.items()):
            if number:
                file.write(f"{word}\t{tag}\t{number}\n")


def write(archive, counted, folder):
    entries, synsets = wordnet(archive)
    counts = {}
    for line in open(counted, encoding="utf-8"):
        word, tag, number = line.rstrip("\n").split("\t")
        counts[word, tag] = int(number)
    everything = sum(number for (_, tag), number in counts.items() if not tag)

    # By how it is written: for each type its meanings, as keys of a synset or as a text with examples.
    words = collections.defaultdict(lambda: collections.defaultdict(list))
    forms = []
    for word, entry in entries.items():
        for kind, about in entry.items():
            letter = TYPES[kind[0]]  # "n-1" and "n-2" are only spoken differently
            words[word][letter] += [sense["synset"] for sense in about["sense"]]
            forms += [(fold(form), word, letter) for form in about.get("form", ()) if fold(form) != fold(word)]
    small = set()
    for word, letter, meanings in small_words():
        words[word][letter] += [(text, tuple(examples)) for text, examples in meanings]
        small.add(word)

    written = collections.defaultdict(set)
    for word in words:
        written[fold(word)].add(word)

    def frequency(word):
        folded = fold(word)
        number = counts.get((folded, ""), 0) / everything
        parts = [part for part in re.split(r"[ -]", folded) if part]
        if not number and len(parts) > 1:
            # Only single words were counted: a guess from the rarest part.
            number = min(counts.get((part, ""), 0) for part in parts) / everything / 100 ** (len(parts) - 1)
        if word in small:
            number = max(number, 1e-5)
        elif word != folded and len(written[folded]) > 1:
            number *= 0.05  # "Reading" the town is counted together with "reading"
        return number

    often = {word: frequency(word) for word in words}
    order = sorted(words, key=lambda word: (-often[word], fold(word), word))
    place = {word: i for i, word in enumerate(order, 1)}

    def type_frequency(word, letter):
        if letter == "i":
            return float("inf")
        return sum(counts.get((fold(word), tag), 0) for tag in TAGS[letter])

    meanings, lines, senses = {}, [], []
    for word in order:
        kinds = sorted(words[word], key=lambda letter: -type_frequency(word, letter))
        fields = [word if word != fold(word) else ""]
        for letter in kinds:
            numbers = []
            for key in dict.fromkeys(words[word][letter]):
                if key not in meanings:
                    if isinstance(key, tuple):
                        text, examples, members = key[0], key[1], [word]
                    else:
                        synset = synsets[key]
                        text = "; ".join(synset["definition"])
                        examples = [one["text"] if isinstance(one, dict) else one for one in synset.get("example", ())]
                        members = synset["members"]
                    same = " ".join(str(place[one]) for one in members if one in place) if len(members) > 1 else ""
                    lines.append("\t".join([clean(text), same, *map(clean, examples)]).rstrip("\t"))
                    meanings[key] = len(lines)
                numbers.append(str(meanings[key]))
            fields.append(letter + " ".join(numbers))
        senses.append("\t".join(fields))

    forms = sorted(set(forms), key=lambda one: (place[one[1]], one))
    folder = pathlib.Path(folder)
    for name, content in (("words", map(fold, order)), ("senses", senses), ("meanings", lines),
                          ("forms", (f"{form}\t{place[word]}\t{letter}" for form, word, letter in forms))):
        data = ("\n".join(content) + "\n").encode("utf-8")
        (folder / (name + ".txt")).write_bytes(data)
        print(f"{name}.txt {len(data):,} bytes, {data.count(10):,} lines")


if __name__ == "__main__":
    {"count": count, "write": write}[sys.argv[1]](*sys.argv[2:])
