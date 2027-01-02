"""Quebra de linha sintática determinística (wrap_syntactic_dp) para os reinseridores de ED3, ED4 e ED5.
Substitui quebras gulosas que deixam artigos, preposições, conjunções ou títulos órfãos no fim da linha,
mantendo estritamente o mesmo número de linhas (zero páginas extras) e respeitando todos os {N} manuais."""
import re

FUNC_WORDS = frozenset({
    "a", "an", "the", "of", "to", "in", "on", "at", "for", "with", "from", "by",
    "into", "onto", "and", "or", "but", "nor", "as", "if", "that", "than",
    "my", "your", "his", "her", "its", "our", "their", "is", "am", "are", "was", "were",
})

DOTTED_PREFIX = frozenset({"mr.", "mrs.", "ms.", "dr.", "st."})

NON_BREAK_PREFIX = frozenset({
    "lord", "lady", "king", "queen", "master", "captain", "mayor", "sage",
    "old", "granny", "uncle", "aunt", "sir", "madame", "high", "prince",
    "princess", "general", "commander", "mentor",
})

_TAG_RE = re.compile(r"\{[^{}]*\}")
_LEAD_PUNCT_RE = re.compile(r"^[\"'(\[{]+")
_TRAIL_CLAUSE_CHARS = frozenset(".,;:!?\"')]-")


def classify_eol_token(raw_tok: str) -> str:
    """Classifica a última palavra de uma linha quebrada:
    'prefix' (título/tratamento preso ao nome seguinte), 'func' (artigo/preposição/auxiliar órfão) ou ''.
    Palavras seguidas de pontuação de pausa/fechamento (ex.: 'Lord,', 'in.', '\"the\"') não são órfãs."""
    t = _LEAD_PUNCT_RE.sub("", _TAG_RE.sub("", raw_tok))
    if not t:
        return ""
    low = t.lower()
    if low in DOTTED_PREFIX:
        return "prefix"
    if t[-1] in _TRAIL_CLAUSE_CHARS:
        return ""
    if low in NON_BREAK_PREFIX:
        return "prefix"
    if low in FUNC_WORDS:
        return "func"
    return ""


def has_orphan_eol(lines: list[str]) -> bool:
    for ln in lines[:-1]:
        toks = ln.strip().split()
        if toks and classify_eol_token(toks[-1]):
            return True
    return False


def syntactic_wrap_words(words: list[str], max_w: int, first_max_w: int, width_fn, greedy_lines: list[str]) -> list[str]:
    """Calcula a quebra ótima por programação dinâmica quando a quebra gulosa deixa palavra funcional órfã
    ou título separado do nome, adotando o resultado SOMENTE se couber no exato mesmo número de linhas de greedy_lines."""
    if len(greedy_lines) <= 1 or len(words) <= 2 or any(not w for w in words):
        return greedy_lines
    if not has_orphan_eol(greedy_lines):
        return greedy_lines

    n = len(words)
    target_k = len(greedy_lines)
    INF = 10**15
    dp = [[INF] * (n + 1) for _ in range(target_k + 1)]
    nxt = [[n] * (n + 1) for _ in range(target_k + 1)]
    dp[0][n] = 0

    for rem_lines in range(1, target_k + 1):
        limit = first_max_w if rem_lines == target_k else max_w
        if limit <= 0:
            continue
        for i in range(0, n - rem_lines + 1):
            best_c = INF
            best_j = n
            for j in range(i + 1, n - rem_lines + 2):
                if rem_lines == 1 and j != n:
                    continue
                seg = " ".join(words[i:j])
                w = width_fn(seg)
                if w > limit:
                    break
                rem_cost = dp[rem_lines - 1][j]
                if rem_cost >= INF:
                    continue
                if j == n:
                    cost = rem_cost
                else:
                    slack = limit - w
                    norm_slack = (slack * 100) // max(1, max_w)
                    cost = norm_slack * norm_slack
                    if w * 4 <= limit:
                        cost += 25000
                    raw_last = words[j - 1]
                    kind = classify_eol_token(raw_last)
                    if kind == "prefix":
                        cost += 250000
                    elif kind == "func":
                        cost += 45000
                    elif w * 2 >= limit and raw_last.endswith((",", ";", ":", "--", "...", ".", "!", "?", '."', '!"', '?"')):
                        cost -= 600
                    cost += rem_cost
                if cost <= best_c:
                    best_c = cost
                    best_j = j
            dp[rem_lines][i] = best_c
            nxt[rem_lines][i] = best_j

    if dp[target_k][0] >= INF:
        return greedy_lines

    out = []
    idx = 0
    for rem_lines in range(target_k, 0, -1):
        j = nxt[rem_lines][idx]
        out.append(" ".join(words[idx:j]))
        idx = j

    if len(out) != target_k or idx != n:
        return greedy_lines
    if width_fn(out[0]) > first_max_w or any(width_fn(ln) > max_w for ln in out[1:]):
        return greedy_lines
    return out
