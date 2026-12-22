"""Texto do ED3 e do ED5: hiragana e katakana em meia largura, um byte por letra.
Meia largura é hiragana; entre ｢ e ｣ é katakana. Letras com dakuten, kanji e sinais são CP932 comum.
O ED4 usa CP932 direto e não precisa disto.
"""
HALF = "ｦｧｨｩｪｫｬｭｮｯｰｱｲｳｴｵｶｷｸｹｺｻｼｽｾｿﾀﾁﾂﾃﾄﾅﾆﾇﾈﾉﾊﾋﾌﾍﾎﾏﾐﾑﾒﾓﾔﾕﾖﾗﾘﾙﾚﾛﾜﾝ"
KATA = "ヲァィゥェォャュョッーアイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワン"
HIRA = "".join(c if c == "ー" else chr(ord(c) - 0x60) for c in KATA)
TO_HIRA, TO_KATA = (str.maketrans(HALF + "｡､･", x + "。、・") for x in (HIRA, KATA))


def decode(raw):
    """bytes de um trecho de texto (sem códigos de controle) -> japonês normal."""
    out, table = [], TO_HIRA
    for c in raw.decode("cp932"):
        if c == "｢":
            table = TO_KATA
        elif c == "｣":
            table = TO_HIRA
        else:
            out.append(c.translate(table))
    return "".join(out)


if __name__ == "__main__":
    assert decode("ジ｢ｭﾘｵ｣ﾆ｢ｸﾘｽﾁｰﾅ｡｣ｻｯｿｸ明日ｶﾗ".encode("cp932")) == "ジュリオにクリスチーナ。さっそく明日から"
    assert decode("ﾄﾞ".encode("cp932"))[0] == "と"
    print("ok")
