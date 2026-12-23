// Fotos da janela do instalador, sem mostrar nada: o formulário é desenhado num bitmap. Compilado e chamado por tests/instalador_fotos.py.
using System;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Windows.Forms;

static class Shots
{
    // Por jogo: situação, disco (0 nenhum, 1 escolhido, 2 já no HD), como acabou ("", "ok", "erro") e chaves dos textos do fim
    static readonly string[][] states = {
        new[] { "vazia", "none 0", "none 0", "none 0" },
        new[] { "cheia", "original 1", "installed 2", "fresh 1" },
        new[] { "avisos", "fresh 0", "interrupted 2", "other 2" },
        new[] { "recusas", "missing 0", "version 1", "original 0" },
        new[] { "outro", "alien 0", "original 1 erro undone+error", "installed 2 ok doneinstall+baddata" },
        new[] { "durante", "original 1", "installed 2", "fresh 1" },
        new[] { "erros", "original 1 erro undone+denied", "installed 2 erro different", "original 1 erro nodisc" },
        new[] { "erros2", "original 1 erro undone+baddisc", "installed 2 erro lost", "original 1 erro undone+error" },
        new[] { "erros3", "original 1 erro unknown", "original 1 erro space", "fresh 1 erro running" },
        new[] { "prontos", "installed 0 ok doneinstall+stilldvd", "installed 2 ok doneverify", "original 1 ok doneremove+aside" } };

    // Fotos.exe pasta-de-saída pasta-comprida escala largura altura sufixo
    [STAThread]
    static void Main(string[] a)
    {
        Application.EnableVisualStyles();
        if (a[0] == "roda") { Act(a[1], a[2], a[3], a[4]); return; }
        float scale = float.Parse(a[2], System.Globalization.CultureInfo.InvariantCulture);
        foreach (var state in states)
            foreach (string lang in new[] { "en", "pt" })
            {
                T.Pt = lang == "pt";
                using (var w = new Window(scale)) Shoot(w, state, a, scale, Path.Combine(a[0], state[0] + "_" + lang + "_" + a[5] + ".png"));
            }
    }

    // Fotos.exe roda jogo install|verify|remove pasta disco : o que os botões fazem, pela janela, sem mostrá-la
    static void Act(string game, string what, string dir, string disc)
    {
        T.Pt = true;
        using (var w = new Window(1))
        {
            var force = w.Handle;
            var c = w.Cards.Find(x => x.Game.Id == game);
            c.Dir.Text = dir;
            if (disc != "") w.TakeDisc(c, disc, disc);
            c.On.Checked = true;
            c.Look();
            w.Words();
            w.Run(what, false);
            while (w.busy) { Application.DoEvents(); System.Threading.Thread.Sleep(10); }
            Console.WriteLine((c.Failed ? "erro: " : "") + c.Text.Replace("\r\n", " ") + " [" + c.Status + "]");
        }
    }

    static string Say(string key, string dir, Game g)
    {
        string file = @"DLLDV\MIDIDEV.DLL";
        if (key == "undone") return T.S(key).Replace(" {0}", "");
        return key == "different" ? string.Format(T.S(key), 17, @"ED3_DT00.DAT, ED3_DT01.DAT, ED3_DT02.DAT...", "\r\n" + string.Format(T.S("baddata"), g.Mark[1])) : key == "nodisc" ? string.Format(T.S(key), g.Short, dir)
            : key == "error" ? string.Format(T.S(key), dir + @"\" + file + ": Não foi possível concluir a operação") : key == "space" ? string.Format(T.S(key), 4720, 1234)
            : string.Format(T.S(key), file, "gagharv_patch\\changed");
    }

    static void Shoot(Window w, string[] state, string[] a, float scale, string to)
    {
        w.StartPosition = FormStartPosition.Manual;
        w.Location = new Point(-20000, -20000);
        w.ShowInTaskbar = false;
        if (a[3] != "0") w.Size = new Size((int)(int.Parse(a[3]) * scale), w.Height);
        var force = w.Handle;
        foreach (Control c in w.Controls) force = c.Handle;
        for (int k = 0; k < w.Cards.Count; ++k)
        {
            var c = w.Cards[k];
            var s = state[k + 1].Split(' ');
            bool has = s[1] == "2", mine = has || s[0] == "installed";
            string dir = Path.Combine(a[1], has ? "com disco" : mine ? "instalado" : "sem", c.Game.Meta("folder"));
            c.Status = s[0];
            c.On.Checked = s[0] != "none";
            c.Dir.Text = s[0] == "none" ? "" : dir;
            c.Disc = s[1] == "1" ? Path.Combine(a[1], c.Game.Title.Replace(":", " -") + ".iso") : "";
            c.Failed = s.Length > 2 && s[2] == "erro";
            c.Text = s.Length < 4 ? null : string.Join(s[3].StartsWith("undone") ? " " : "\r\n", s[3].Split('+').Select(x => Say(x, dir, c.Game)));
        }
        if (state[0] == "durante") w.Busy(w.Cards[0].Game.Short + ": " + T.S("copying"), 43); else w.Idle();
        w.PerformLayout();
        using (var b = new Bitmap(w.Width, w.Height))
        {
            w.DrawToBitmap(b, new Rectangle(Point.Empty, w.Size));
            b.Save(to);
        }
        string name = Path.GetFileName(to);
        if (TextRenderer.MeasureText(w.Text, SystemFonts.CaptionFont).Width > w.Width - 200 * scale) Console.WriteLine("corta: " + name + ": " + w.Text);      // ícone e três botões
        foreach (Control c in w.Controls)
        {
            if (c.Right > w.ClientSize.Width || c.Bottom > w.ClientSize.Height) Console.WriteLine("fora: " + name + ": " + c.Text);
            foreach (Control d in w.Controls)
                if (d != c && d.Bounds.IntersectsWith(c.Bounds)) Console.WriteLine("sobrepõe: " + name + ": " + c.Text + " / " + d.Text);
            if (c is TextBox && ((TextBox)c).ScrollBars != ScrollBars.None) { Console.WriteLine("(rola: " + name + ")"); continue; }
            if (c.Text == "" || !(c is Label || c is ButtonBase || c is TextBox && ((TextBox)c).Multiline)) continue;
            int room = (int)((c is CheckBox ? 20 : c is Button ? 8 : 0) * scale);      // texto que não cabe no rótulo ou no botão
            var size = TextRenderer.MeasureText(c.Text, c.Font, new Size(c.Width - room, 9999), c is ButtonBase ? TextFormatFlags.SingleLine : TextFormatFlags.WordBreak);
            if (size.Width > c.Width - room + 4 || size.Height > c.Height + 1) Console.WriteLine("corta: " + name + ": " + c.Text + " " + size + " em " + c.Size);
        }
    }
}
