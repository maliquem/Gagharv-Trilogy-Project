"""Troca britanismos por inglês americano nos lotes parados. py -3 tools/americano.py [ed3/010 ed4/022 ...: lotes em andamento, que ficam de fora]"""
import re, sys
from pathlib import Path

R = [(re.compile(a), b) for a, b in [
    (r"\b([Cc]ome|[Gg]o|[Cc]oming|[Gg]oing|[Aa]ll|[Ww]ay|[Tt]urn|[Ll]ook|[Ss]tep|[Ww]alk|[Gg]ather|[Ss]how) round\b(?! and round)", r"\1 around"),
    (r"play with you lot", "play with you kids"),
    (r"([!.]|right there|Come on|[Mm]ove on)(,?) you lot([!,])", r"\1\2 all of you\3"),
    (r"Hey, you lot!", "Hey, you there!"),
    (r"([Ii]t's|matter with|So) you lot\b(?! were)", r"\1 you folks"),
    (r"\bYou lot (look|seem|watch)", r"You folks \1"),
    (r"\b([Yy])ou lot\b", r"\1ou people"),
    (r"is this lot!", "are these people!"),
    (r"\bthat lot turn\b", "that bunch turns"),
    (r"\b([Tt]hat|[Tt]his) lot\b", r"\1 bunch"),
    (r"(?<!hank you )\bever so (?!slightly)", "so "),
    (r"work it off properly, mind\.", "work it off properly, you hear?"),
    (r"against you going, mind\.", "against you going, you understand."),
    (r"in the capital, mind\.", "in the capital, of course."),
    (r"that far, mind\.", "that far, though."),
    (r"\bhaven't got\b(?! (?:on|is|as)\b)", "don't have"),
    (r"\bhasn't got\b(?! (?:on|is|as)\b)", "doesn't have"),
    (r"((?:'s|\b[Hh]as|\b[Hh]ave|\b[Hh]ad)(?: (?!where)\w+){0,3}) got to(?=[.,?!])", r"\1 gotten to"),
    (r"\bloads of\b", "lots of"),
    (r"\bI fancy I heard\b", "I thought I heard"),
]]


def americano(t):
    for a, b in R:
        t = a.sub(b, t)
    return t


if __name__ == "__main__":
    assert americano("My eyes go round and round. Come round, you lot. You look ever so well.") == "My eyes go round and round. Come around, you people. You look so well."
    assert americano("Get a move on, you lot! Thank you ever so much.") == "Get a move on, all of you! Thank you ever so much."
    assert americano("So that's where you got to.") == "So that's where you got to."; assert americano("I haven't got any. Where's Old Miguel got to, I wonder. I've got to go.") == "I don't have any. Where's Old Miguel gotten to, I wonder. I've got to go."
    raiz, fora = Path(__file__).resolve().parent.parent, set(sys.argv[1:])
    for f in [*raiz.glob("traducao/ed?/en/*.tsv"), *raiz.glob("work/lotes/ed?/*/passo2.tsv")]:
        j, l = (f.parts[-3], f.stem) if f.parent.name == "en" else (f.parts[-3], f.parts[-2])
        if f"{j}/{l}" in fora:
            continue
        a = f.read_bytes().decode("utf-8")
        b = americano(a)
        if a != b:
            f.write_bytes(b.encode("utf-8"))
            if f.parent.name == "en":
                print(*[f"{j}/{l} {y}" for x, y in zip(a.split("\n"), b.split("\n")) if x != y], sep="\n")
