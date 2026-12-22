"""Registra no gametrans as amostras e o estilo escolhido por ela em 2026-12-22. Uso: python -X utf8 tools/estilo.py <jogo>..."""
import json, pathlib, subprocess, sys
R = pathlib.Path(__file__).resolve().parent.parent / "traducao"
ESTILOS = [
    ("natural_storybook", "Natural, storybook narration", "Living people talking, and a narrator telling a well-loved tale aloud.", json.loads((R / "serie/estilo.json").read_text("utf-8"))["prose"]),
    ("crisp_cinematic", "Crisp Cinematic", "Short and dry, like film subtitles.", "Lean lines, short sentences, strong verbs; keep every plot fact."),
    ("period_literary", "Period Literary", "Formal and raised, like an old romance.", "Fuller cadence and period diction; few contractions."),
]
# id da linha, e a mesma fala nos três estilos acima (as que ela viu)
AMOSTRAS = {"ed3": ("c0_000_ev01", """001
Well, Julio.{N}Tomorrow's the big day. Your pilgrimage begins.
Tomorrow, Julio.{N}Your pilgrimage.
So, Julio.{N}Tomorrow at last your pilgrimage begins.

002
...It isn't until tomorrow, though.{N}So why are you already wearing your pilgrim's robe?
...Tomorrow.{N}So why the robe already?
...Yet it is not until tomorrow.{N}Why, then, do you wear your pilgrim's robe already?

003
Why not?{N}It's not like it'll wear out.
Why not?{N}It won't wear out.
And why should I not?{N}It will hardly wear away."""), "ed4": ("1_052_RD00000_01", """029
At the festival, Lady Nephthys grants you{N}one wish. Just one.
At the festival, Lady Nephthys{N}grants one wish.
At the festival, Lady Nephthys{N}will grant a single wish.

030
...So?
...So?
...And what of it?

031
So make a wish!
So wish!
Then you must wish!

032
She'll grant it. I know she will!
She'll grant it!
She will surely grant it!"""), "ed5": ("c0_m024_02", """014
Ow!{N}Grandpa, I said quit stepping on my head!
Ow!{N}Off my head, Grandpa!
Ow!{N}Grandfather, I beg you, do not tread upon my head!

015
This is no time to fuss over details!{N}You hurry up too!
No time for that!{N}Move!
This is no hour for trifles!{N}Make haste!

017
D-Don't fight at a time like this!
Don't fight! Not now!
Pray, do not quarrel at such a time!""")}
# o resto de cada cena, que o registro exige: um inglês só, não mostrado a ela
RESTO = {"ed3": (4, """I can't help worrying.{N}Will he and Chris really be all right on their own?
We'll be fine.{N}You don't have to worry so much.
Oh, really?{N}Who was it that got lost running an errand to Laguna{N}and bawled his eyes out?
I was only ten back then!
Either way, it'll be trouble if he's got my sense of direction.
It would be a catastrophe.
...Anyway, tonight we celebrate.
Yes, let's.{N}I'll cook us a proper feast.
So here's the thing.{N}You know how the boars come out on the western plain this time of year?
Yes...{N}A nice big boar would be just right{N}for a send-off.
{x14}Julio was handed the {ITEM}.
W-Wait a minute. What are you getting at?
You're a hunter's son.{N}Go and catch the main course{N}for your own send-off!
I'll be waiting right here.
And I'll have the pot ready for you, dear.
How is this supposed to be MY party?!
All right, off you go.{N}It's been a while since we've had{N}a good big boar on the table.
You can't get lost on the western plain,{N}so I can wait with an easy mind.{N}But do hurry back.
You and Chris still have to see the mayor today{N}and hear what he has to say about the journey.
Christina. Are you ready for tomorrow?{N}Don't leave it until the last minute.{N}Pack everything you need today.
I'm fine, Mother.{N}It's Julio you should worry about,{N}not me.
Honestly, that Julio.{N}He's still such a crybaby,{N}and he can't do a thing without me...
The pilgrimage starts tomorrow.{N}Is he really going to be all right?
My, my. Listen to you, Chris...{N}Playing the big sister.
Julio has his manly side too, you know.{N}There's no need to worry.
Oh, that's right, Chris.{N}We may be out of medicinal herbs.
Have a look in that cabinet, would you?"""),
"ed4": (1, """...Hey.
Ah!
Avin, are you leaving already?
...I'm done here.
Oh...
See you.
W-Wait a second!
What?
Um, well... It's just...
...I'm sorry about today.{N}I got all excited by myself...
Next time we'll do whatever you like, Avin.{N}So let's play again tomorrow. All right?
......
Sorry, but I'm not in the mood.
When I think about Aimel...
Aimel...?
......
Who's that? It's a girl's name, isn't it?
My sister.
...Aimel is...
...What's wrong?
{G}Just leave me alone!{P}
...It's none of your business!
Um, Avin... Wait!
Just one thing. Hear me out on just one thing!
......
There's a festival coming up in Urt.
It's to thank Lady Nephthys on the mountain{N}for the autumn harvest.
...And?
-
-
-
-
...That's all I wanted to say.{N}Sorry for holding you up.
Well, see you!
......
...A wish... huh...
Hey, Avin.
...What is it?
What would you wish for, Avin?"""),
"ed5": (1, """Ow!
Hm?
Grandpa, quit stepping on my head!
Sorry, my boy, sorry.
Una!{N}Haven't you reached the bottom yet?
Not yet... I think...{N}It's really deep.
{C13}Snap.
...What was that sound?
It couldn't be the rope...
Just your imagination, eh?
{C13}{S28}Snap.
There it is again!
That's not good.{N}Una, hurry it up down there!
-
-
Oh, come on!{N}You didn't have to climb on at the same time, Grandpa!{N}Three people on one rope is too much weight!
-
{C13}{S36}SNAP!
Ah.
Aaah!
It broke!
Amateur.
......
You're scaring the fish.
......
Don't blame me because you can't catch any.
Amateur.
I'm an amateur, so I'm practicing.
You haven't caught anything either, Grandpa.
Amateur yourself.
What was that, you amateur?
Right back at you, amateur!
{S28}Amateur!!
{S28}Amateur!!
{S36}Amateur!!
You two are fighting again.
Oh, Una.""")}
NOTA = "Escolha dela em 2026-12-22, vendo as tres versoes das mesmas falas: natural, com narracao de livro de historias, para os tres jogos. As demais falas da cena repetem um ingles so e nao foram mostradas a ela."


def chama(todo):
    m = [dict(jsonrpc="2.0", id=0, method="initialize", params=dict(protocolVersion="2024-11-05", capabilities={}, clientInfo=dict(name="estilo", version="1")))]
    m += [dict(jsonrpc="2.0", id=i, method="tools/call", params=dict(name="style_pitch", arguments=a)) for i, a in enumerate(todo, 1)]
    r = subprocess.run(["gametrans", "mcp"], input="\n".join(json.dumps(x, ensure_ascii=False) for x in m) + "\n", capture_output=True, text=True, encoding="utf-8", timeout=300)
    return [json.loads(l) for l in r.stdout.splitlines() if l.startswith("{")][1:]


for jogo in sys.argv[1:]:
    cena, texto = AMOSTRAS[jogo]
    B = [b.splitlines() for b in texto.split("\n\n")]
    n, resto = RESTO[jogo]
    fixo = {f"{cena}_{i:03}": t for i, t in enumerate(resto.splitlines(), n)}
    ops = [dict(option_id=o, label=l, philosophy=p, prose_directives=d, sample_renders=[dict(scene_id=cena, target_lang="en", lines=fixo | {f"{cena}_{b[0]}": b[k] for b in B})])
           for k, (o, l, p, d) in enumerate(ESTILOS, 1)]
    P = dict(project_dir=str(R / jogo))
    for r in chama([P | dict(action="propose", scene_ids=[cena], options=ops), P | dict(action="select", option_id=ESTILOS[0][0], approved_by_user=True, user_notes=NOTA)]):
        ruim = "error" in r or r["result"].get("isError")
        print(jogo, "ERRO" if ruim else "ok", json.dumps(r, ensure_ascii=False)[:700 if ruim else 160])
