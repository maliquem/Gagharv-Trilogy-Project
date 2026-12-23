// Instalador da trilogia Gagharv em inglês, com cópia de segurança. Um só programa para os três jogos; o que muda por jogo vem no pacote embutido.
// Tudo que é nosso fica anotado em gagharv_patch\journal.txt antes de tocar no jogo: uma instalação interrompida se retoma ou se desfaz.
// Montado por tools/pacote.py com o csc do Windows (C# 5). Descrição e origem do código: docs/instalador.md. Uso sem janela: README.txt.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("The Legend of Heroes III, IV and V - English version setup")]
[assembly: AssemblyVersion("1.0.0.0")]

class PatchError : Exception { public PatchError(string key, params object[] a) : base(string.Format(T.S(key), a)) { } }

// F: arquivo do jogo trocado ou acrescentado. X: dado do disco copiado para o HD. B: arquivo do jogo instalado a partir do disco, só enquanto
// a instalação não termina. M: pasta criada.
class Entry { public char Kind; public string Path, Old = "-", New = "-"; }

class Journal
{
    public string State = "", Version = "", Game = "";          // State: "installing", "installed" ou "" (nada nosso aqui). Game vazio: anotado antes de haver este campo
    public List<Entry> All = new List<Entry>();
    readonly string file;

    public Journal(string dir)
    {
        file = Path.Combine(dir, Files.Home, "journal.txt");
        if (!File.Exists(file)) return;
        State = "installing";
        foreach (var line in File.ReadAllLines(file))
        {
            var f = line.Split('\t');
            if ((f.Length == 3 || f.Length == 4) && f[0] == "state") { State = f[1]; Version = f[2]; Game = f.Length == 4 ? f[3] : ""; continue; }
            if (f.Length != 5 || f[4] != "." || f[0].Length != 1 || f[1].Contains("..") || Path.IsPathRooted(f[1])) continue;   // linha cortada
            All.Add(new Entry { Kind = f[0][0], Path = f[1], Old = f[2], New = f[3] });
        }
    }

    public bool Alien(string id) { return Game != "" && Game != id; }
    public IEnumerable<Entry> Of(string kinds) { return All.Where(e => kinds.IndexOf(e.Kind) >= 0); }

    static string Line(Entry e) { return e.Kind + "\t" + e.Path + "\t" + e.Old + "\t" + e.New + "\t.\r\n"; }

    // O plano inteiro de uma vez: ou o anterior ou o novo
    public void Write()
    {
        using (var f = new FileStream(file + ".new", FileMode.Create))
        {
            var b = Encoding.UTF8.GetBytes("state\t" + State + "\t" + Version + (Game == "" ? "" : "\t" + Game) + "\r\n" + string.Concat(All.Select(Line)));
            f.Write(b, 0, b.Length);
            f.Flush(true);
        }
        Files.Move(file + ".new", file);
    }

    public void Delete() { File.Delete(file); }
}

static class Files
{
    public const string Home = "gagharv_patch";

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool MoveFileEx(string from, string to, int flags);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool GetDiskFreeSpaceEx(string dir, out ulong free, out ulong total, out ulong all);

    public static string At(string dir, string path) { return Path.Combine(dir, path); }
    public static string Backup(string dir, string path) { return Path.Combine(dir, Home, "original", path); }
    public static string Fresh(string dir, string path) { return Path.Combine(dir, Home, "new", path); }

    public static string Hash(string path)
    {
        if (!File.Exists(path)) return "-";
        using (var s = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1 << 20))
        using (var sha = new SHA256Cng())
            return Hex(sha.ComputeHash(s));
    }

    public static string Hex(byte[] b) { return BitConverter.ToString(b).Replace("-", "").ToLowerInvariant(); }

    // O antivírus abre por um instante o arquivo recém-gravado, e nessa hora o Windows recusa trocar, apagar ou recriar
    static void Patiently(Action what)
    {
        for (int left = 15; ; --left)
            try { what(); return; }
            catch (Exception e)
            {
                if (left == 0 || !(e is IOException || e is UnauthorizedAccessException)) throw;
                Thread.Sleep(200);
            }
    }

    // De uma vez só, no mesmo disco: ou o antigo ou o novo, nunca metade
    public static void Move(string from, string to)
    {
        Patiently(() =>
        {
            if (File.Exists(to)) File.SetAttributes(to, FileAttributes.Normal);
            if (MoveFileEx(from, to, 1 | 8)) return;
            int code = Marshal.GetLastWin32Error();
            if (code == 5) throw new UnauthorizedAccessException(to);
            throw new IOException(to + ": " + new System.ComponentModel.Win32Exception(code).Message);
        });
    }

    public static void Delete(string path) { Patiently(() => { if (File.Exists(path)) { File.SetAttributes(path, FileAttributes.Normal); File.Delete(path); } }); }

    public static FileStream Create(string path)                                      // com a pasta
    {
        FileStream f = null;
        Patiently(() => { Directory.CreateDirectory(Path.GetDirectoryName(path)); f = File.Create(path); });
        return f;
    }

    public static void DeleteDir(string path)
    {
        if (!Directory.Exists(path)) return;
        foreach (var f in Directory.GetFiles(path, "*", SearchOption.AllDirectories)) Delete(f);
        Directory.Delete(path, true);
    }

    public static bool Empty(string path) { return !Directory.EnumerateFileSystemEntries(path).Any(); }

    public static void Prune(string path)                                             // só pastas vazias
    {
        if (!Directory.Exists(path)) return;
        foreach (var d in Directory.GetDirectories(path)) Prune(d);
        if (Empty(path)) Directory.Delete(path);
    }

    // Teste (tests/instalador.py): para o programa neste ponto para ser encerrado, ou finge pouco espaço
    public static void Point(string name)
    {
        if (Environment.GetEnvironmentVariable("GAG_SETUP_STOP") != name) return;
        Program.Say("stopped at " + name);
        Thread.Sleep(Timeout.Infinite);
    }

    public static ulong Free(string dir)
    {
        ulong free, total, all;
        string test = Environment.GetEnvironmentVariable("GAG_SETUP_FREE");
        if (test != null) return ulong.Parse(test);
        return GetDiskFreeSpaceEx(dir, out free, out total, out all) ? free : ulong.MaxValue;
    }
}

// Entradas dos pacotes `LB DAT` da Falcom. A mesma conta de tools/lbdat.py: o resultado tem de ser igual byte a byte.
static class Lb
{
    public static byte[] Unpack(byte[] e, int p)
    {
        var o = new List<byte>(1 << 16);
        while (true)
        {
            int n = e[p] | e[p + 1] << 8;
            if (n < 3) throw new InvalidDataException("LB DAT");
            if (e[p + 2] != 0) Mode1(e, p + 2, p + n, o); else Mode2(e, p + 2, o);
            p += n;
            if (p >= e.Length || e[p++] == 0) return o.ToArray();
        }
    }

    static void Again(List<byte> o, int back, int n) { for (; n > 0; --n) o.Add(o[o.Count - back]); }
    static void Fill(List<byte> o, byte v, int n) { for (; n > 0; --n) o.Add(v); }

    static void Mode1(byte[] c, int p, int end, List<byte> o)
    {
        for (int back = 0; p < end;)
        {
            int x = c[p++];
            if ((x & 0x80) != 0) { back = (x & 0x1F) << 8 | c[p++]; Again(o, back, (x >> 5 & 3) + 4); }
            else if ((x & 0x60) == 0x60) Again(o, back, x & 0x1F);
            else if ((x & 0x40) != 0)
            {
                int n = x & 0x0F;
                if ((x & 0x10) != 0) n = n << 8 | c[p++];
                Fill(o, c[p++], n + 4);
            }
            else
            {
                int n = x & 0x1F;
                if ((x & 0x20) != 0) n = n << 8 | c[p++];
                for (; n > 0; --n) o.Add(c[p++]);
            }
        }
    }

    static void Mode2(byte[] c, int start, List<byte> o)
    {
        int p = start + 2, bits = 8, flags = c[start + 1];
        Func<int> bit = () =>
        {
            if (bits == 0) { flags = c[p] | c[p + 1] << 8; bits = 16; p += 2; }
            int v = flags & 1;
            flags >>= 1;
            --bits;
            return v;
        };
        Func<int, int> num = k => { int v = 0; for (; k > 0; --k) v = v << 1 | bit(); return v; };
        while (true)
        {
            if (bit() == 0) { o.Add(c[p++]); continue; }
            int back, n;
            if (bit() == 1)
            {
                back = num(5) << 8 | c[p++];
                if (back == 0) return;
                if (back == 1)
                {
                    if (bit() == 1) { n = num(4) << 8; n |= c[p++]; } else n = num(4);
                    Fill(o, c[p++], n + 14);
                    continue;
                }
            }
            else back = c[p++];
            for (n = 2; n < 6 && bit() == 0;) ++n;
            if (n == 6) n = bit() == 1 ? num(3) + 6 : c[p++] + 14;
            Again(o, back, n);
        }
    }

    static void Literal(byte[] d, int from, int end, List<byte> c)
    {
        for (int n; from < end; from += n)
        {
            n = Math.Min(0x1FFF, end - from);
            c.Add((byte)(0x20 | n >> 8));
            c.Add((byte)n);
            c.AddRange(new ArraySegment<byte>(d, from, n));
        }
    }

    static void Block(List<byte> o, List<byte> c, bool more)
    {
        o.Add((byte)(c.Count + 2));
        o.Add((byte)(c.Count + 2 >> 8));
        o.AddRange(c);
        o.Add((byte)(more ? 1 : 0));
    }

    public static byte[] Pack(byte[] d)                                               // só com literais: roteiros
    {
        var o = new List<byte>(d.Length + 64);
        for (int i = 0, step = 7 * 0x1FFF; i == 0 || i < d.Length; i += step)
        {
            var c = new List<byte>();
            Literal(d, i, Math.Min(i + step, d.Length), c);
            if (d.Length == 0) c.AddRange(new byte[] { 0x20, 0 });
            Block(o, c, i + step < d.Length);
        }
        return o.ToArray();
    }

    public static byte[] Squeeze(byte[] all)                                          // comprimindo: imagens
    {
        const int Chunk = 0x8000;
        var o = new List<byte>(all.Length);
        for (int i = 0; i == 0 || i < all.Length; i += Chunk)
        {
            var d = all.Skip(i).Take(Chunk).ToArray();
            var c = new List<byte>();
            var last = new Dictionary<uint, List<int>>();
            Action<int> note = k =>
            {
                if (k + 4 > d.Length) return;
                List<int> at;
                uint key = BitConverter.ToUInt32(d, k);
                if (!last.TryGetValue(key, out at)) last[key] = at = new List<int>();
                at.Add(k);
            };
            int p = 0, lit = 0;
            while (p < d.Length)
            {
                int r = 1, m = 0, q = 0;
                while (r < 4099 && p + r < d.Length && d[p + r] == d[p]) ++r;
                List<int> seen;
                if (p + 4 <= d.Length && last.TryGetValue(BitConverter.ToUInt32(d, p), out seen))
                    for (int k = seen.Count - 1; k >= 0 && k >= seen.Count - 24 && p - seen[k] <= 0x1FFF && m <= 258; --k)
                    {
                        int n = 4;
                        while (p + n < d.Length && d[seen[k] + n] == d[p + n]) ++n;
                        if (n > m) { m = n; q = seen[k]; }
                    }
                note(p);
                if (Math.Max(r, m) < 4) { ++p; continue; }
                Literal(d, lit, p, c);
                if (r >= m)
                {
                    int n = r - 4;
                    if (n > 15) { c.Add((byte)(0x50 | n >> 8)); c.Add((byte)n); } else c.Add((byte)(0x40 | n));
                    c.Add(d[p]);
                    p += r;
                }
                else
                {
                    int back = p - q, first = Math.Min(m, 7);
                    c.Add((byte)(0x80 | first - 4 << 5 | back >> 8));
                    c.Add((byte)back);
                    for (int rest = m - first; rest > 0; rest -= 31) c.Add((byte)(0x60 | Math.Min(rest, 31)));
                    for (int k = p + 1; k < p + Math.Min(m, 64); ++k) note(k);
                    p += m;
                }
                lit = p;
            }
            Literal(d, lit, d.Length, c);
            Block(o, c, i + Chunk < all.Length);
        }
        return o.ToArray();
    }
}

// Um dos três jogos. Linhas do files.txt do pacote, campos separados por tab: ver tools/pacote.py
class Game
{
    readonly ZipArchive zip;
    readonly List<string[]> items;
    readonly string version, exe;
    public readonly string Id, Title, Short;
    public readonly string[] Mark;                                                    // D: o arquivo que só o disco tem; diz também de que jogo é o disco
    public readonly List<string> Notes = new List<string>();                          // o que a pessoa precisa saber no fim
    public static Action<string, int> Step = (text, percent) => { };
    public static volatile bool Stop;                                                 // a pessoa quis fechar a janela

    public static readonly List<Game> All = new[] { "ed3", "ed4", "ed5" }.Where(id => Assembly.GetExecutingAssembly().GetManifestResourceNames().Contains(id)).Select(id => new Game(id)).ToList();

    Game(string id)
    {
        Id = id;
        zip = new ZipArchive(Assembly.GetExecutingAssembly().GetManifestResourceStream(id), ZipArchiveMode.Read);
        using (var s = new StreamReader(zip.GetEntry("files.txt").Open(), Encoding.UTF8))
            items = s.ReadToEnd().Split('\n').Where(l => l != "").Select(l => l.Split('\t')).ToList();
        version = Meta("version");
        exe = Meta("exe");
        Title = Meta("title");
        Short = Title.Split(':')[0];
        Mark = Of("D")[0];
    }

    public string Meta(string key) { return items.First(i => i[0] == "G" && i[1] == key)[2]; }
    List<string[]> Of(string kind) { return items.Where(i => i[0] == kind).ToList(); }

    static void MayStop() { if (Stop) throw new PatchError("stopped"); }

    // ---------------------------------------------------------------- situação
    // "none": nenhuma pasta escolhida. "fresh": pasta vazia, o jogo sai do disco. "missing": outra coisa ali. "version", "original", "interrupted",
    // "other" (outra versão da tradução), "alien" (outro jogo da trilogia) ou "installed".
    public string Status(string dir)
    {
        if (dir == "") return "none";
        var j = new Journal(dir);
        if (j.Alien(Id)) return "alien";
        if (j.State == "installing") return "interrupted";
        if (!File.Exists(Files.At(dir, exe)))
            return j.State == "" && (!Directory.Exists(dir) || Directory.EnumerateFileSystemEntries(dir).All(p => Path.GetFileName(p) == Files.Home)) ? "fresh" : "missing";
        if (j.State == "installed") return j.Version == version ? "installed" : "other";
        return Files.Hash(Files.At(dir, exe)) == Of("F").Find(i => i[1] == exe)[3] ? "original" : "version";
    }

    public static bool HasPatch(string dir) { return dir != "" && File.Exists(Path.Combine(dir, Files.Home, "journal.txt")); }
    public bool Holds(string dir) { return File.Exists(Files.At(dir, exe)); }

    string damaged;                                                                   // a pasta em que esse dado, copiado por nós, foi lido e está estragado: vale como se faltasse

    // O dado de 2 a 3 GB que o jogo só lê do disco já está no HD
    public bool HasDisc(string dir) { return dir != "" && dir != damaged && DiscSize(dir, Mark); }
    public string DiscWords(string dir) { return dir == damaged ? string.Format(T.S("baddata"), Mark[1]) : HasDisc(dir) ? "" : T.S("stilldvd"); }
    static bool DiscSize(string dir, string[] i) { var f = new FileInfo(Files.At(dir, i[1])); return f.Exists && f.Length == long.Parse(i[4]); }

    // O jogo recebe o caminho na tabela de letras do Windows: letra que não está nela vira "?" e ele fecha.
    // shortcut: só avisa; tirar quando a DLL de cada jogo entregar um caminho sem essas letras (docs/instalador.md)
    public bool Opens(string dir)
    {
        return Encoding.Default.GetString(Encoding.Default.GetBytes(dir)) == dir;
    }

    // O jogo na pasta escolhida ou dentro dela; se não há jogo e a pasta tem outras coisas, a pasta nova que ele vai ganhar ali
    public string Folder(string picked)
    {
        string inside = Path.Combine(picked, Meta("folder"));
        return Status(picked) != "missing" ? picked : inside;
    }

    public string Find()
    {
        string here = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'), up = Path.GetDirectoryName(here) ?? here;
        var falcom = new[] { Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles), @"C:\" }
            .Select(p => Path.Combine(p, "FALCOM"));                                  // onde o instalador da Falcom põe
        return new[] { here, up }.Concat(new[] { here, up }.Concat(falcom).Select(d => Path.Combine(d, Meta("folder")))).FirstOrDefault(Holds) ?? "";
    }

    // Diferenças entre a pasta e o que foi instalado
    public List<string> Verify(string dir)
    {
        var bad = new List<string>();
        var j = new Journal(dir);
        if (j.Alien(Id)) throw new PatchError("alien");
        if (j.State != "installed") throw new PatchError(j.State == "" ? "nothing" : "interrupted");
        int k = 0;
        damaged = null;
        foreach (var e in j.All)
        {
            MayStop();
            Step(T.S("checking"), k++ * 100 / j.All.Count);
            if (e.Kind != 'M' && Files.Hash(Files.At(dir, e.Path)) != e.New)
            {
                bad.Add(e.Path);
                if (e.Kind == 'X' && DiscSize(dir, Mark)) damaged = dir;
            }
            if (e.Kind == 'F' && e.Old != "-" && Files.Hash(Files.Backup(dir, e.Path)) != e.Old) bad.Add(Path.Combine(Files.Home, "original", e.Path));
        }
        return bad;
    }

    static FileStream Lock(string dir)
    {
        Directory.CreateDirectory(Files.At(dir, Files.Home));
        try { return new FileStream(Path.Combine(dir, Files.Home, "lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None, 1, FileOptions.DeleteOnClose); }
        catch (IOException) { throw new PatchError("twice"); }
    }

    void MustBeClosed(string dir, IEnumerable<string> paths)
    {
        foreach (var p in paths.Concat(new[] { exe }).Distinct())
        {
            string f = Files.At(dir, p);
            if (!File.Exists(f)) continue;
            bool locked = (File.GetAttributes(f) & FileAttributes.ReadOnly) != 0;    // só leitura: o atributo sai na troca e volta na remoção
            try { new FileStream(f, FileMode.Open, locked ? FileAccess.Read : FileAccess.ReadWrite, FileShare.None).Dispose(); }
            catch (IOException) { throw new PatchError("running", p); }
        }
    }

    // As pastas que faltam para estes caminhos: a remoção só apaga as que nós criamos
    static List<Entry> Missing(string dir, IEnumerable<string> paths)
    {
        var r = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var p in paths)
            for (string d = Path.GetDirectoryName(p); !string.IsNullOrEmpty(d); d = Path.GetDirectoryName(d))
                if (!Directory.Exists(Files.At(dir, d))) r.Add(d);
        return r.Select(d => new Entry { Kind = 'M', Path = d }).ToList();
    }

    // ---------------------------------------------------------------- instalar
    // Onde está o original de `path` agora: no lugar dele ou na cópia de segurança
    static string Original(string dir, string path, string sum, Dictionary<string, string> known)
    {
        foreach (var f in new[] { Files.At(dir, path), Files.Backup(dir, path) })
        {
            if (!known.ContainsKey(f)) known[f] = Files.Hash(f);
            if (known[f] == sum) return f;
        }
        return null;
    }

    // Trechos copiados de `from` e bytes novos: make() de tools/pacote.py
    static void Apply(BinaryReader r, byte[] from, Stream o, long size)
    {
        for (long left = size; left > 0;)
        {
            int n = r.ReadInt32();
            o.Write(r.ReadBytes(n), 0, n);
            int at = r.ReadInt32(), count = r.ReadInt32();
            o.Write(from, at, count);
            if (n + count == 0) throw new InvalidDataException();
            left -= n + count;
        }
    }

    // i: F caminho origem soma-da-origem soma-nova tamanho diferença
    void Build(string[] i, string old, string made)
    {
        var from = old == null ? new byte[0] : File.ReadAllBytes(old);
        using (var r = new BinaryReader(zip.GetEntry(i[6]).Open()))
        using (var o = Files.Create(made))
        {
            // antes, as entradas comprimidas que mudam: abre a do original da pessoa, põe a diferença e comprime de novo
            var fresh = new MemoryStream();
            for (int n = r.ReadInt32(); n > 0; --n)
            {
                var entry = Lb.Unpack(from, r.ReadInt32());
                bool squeeze = r.ReadByte() == 1;
                var data = new MemoryStream();
                Apply(r, entry, data, r.ReadInt32());
                var b = squeeze ? Lb.Squeeze(data.ToArray()) : Lb.Pack(data.ToArray());
                fresh.Write(b, 0, b.Length);
            }
            Apply(r, from.Concat(fresh), o, long.Parse(i[5]));
            o.Flush(true);
        }
        if (Files.Hash(made) != i[4]) throw new PatchError("broken", i[1]);
    }

    public void Install(string dir, string disc)
    {
        dir = Path.GetFullPath(dir);
        Notes.Clear();
        string status = Status(dir);
        if (status == "missing" || status == "version" || status == "alien") throw new PatchError(status, exe);
        bool made = !Directory.Exists(dir);
        try { using (Lock(dir)) InstallLocked(dir, disc, status == "fresh"); }
        finally
        {
            Clean(dir);
            if (made && Directory.Exists(dir) && Files.Empty(dir)) Directory.Delete(dir);
        }
    }

    static void Clean(string dir)
    {
        try { Files.DeleteDir(Path.Combine(dir, Files.Home, "new")); Files.Prune(Files.At(dir, Files.Home)); }
        catch (IOException) { } catch (UnauthorizedAccessException) { }              // antivírus com o arquivo aberto: a próxima vez apaga
    }

    void InstallLocked(string dir, string place, bool fresh)
    {
        // 1. conferir tudo antes de mudar qualquer coisa
        Files.DeleteDir(Path.Combine(dir, Files.Home, "new"));
        var j = new Journal(dir);
        bool first = j.State == "";
        j.Game = Id;
        var known = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var import = new List<string[]>();                                           // B e D: caminho, caminho no disco, soma, tamanho
        if (fresh || j.Of("B").Any()) import.AddRange(Of("B").Where(i => !File.Exists(Files.At(dir, i[1])) && !File.Exists(Files.Backup(dir, i[1]))));
        var coming = new HashSet<string>(import.Select(i => i[1]), StringComparer.OrdinalIgnoreCase);
        Step(T.S("checking"), 0);
        damaged = DiscSize(dir, Mark) && j.Of("X").Any() && Files.Hash(Files.At(dir, Mark[1])) != Mark[3] ? dir : null;
        if (!HasDisc(dir)) import.Add(Mark);
        Disc disc = null;
        if (import.Count > 0 && !string.IsNullOrEmpty(place))
        {
            string found = Disc.Locate(place, Mark);
            if (found == null) throw new PatchError("nodisc", Short, place);
            disc = Disc.Open(found);
        }
        if (disc == null && coming.Count > 0) throw new PatchError("needdisc", Short);
        if (disc == null) import.Clear();
        if (dir.Length > 180) throw new PatchError("long");
        var todo = Of("F");
        for (int k = 0; k < todo.Count; ++k)
        {
            var i = todo[k];
            MayStop();
            Step(T.S("checking"), k * 100 / todo.Count);
            if (i[2] != "-" && !coming.Contains(i[2]) && Original(dir, i[2], i[3], known) == null)
                throw new PatchError(File.Exists(Files.At(dir, i[2])) ? "unknown" : "absent", i[2]);
        }
        CheckBackups(dir, j);
        MustBeClosed(dir, todo.Select(i => i[1]).Concat(j.Of("F").Select(e => e.Path)));
        ulong need = 16 << 20;
        foreach (var i in todo) need += 2 * ulong.Parse(i[5]);                        // o arquivo novo e a cópia do original
        foreach (var i in import) need += ulong.Parse(i[4]);
        if (Files.Free(dir) < need) throw new PatchError("space", (need >> 20) + 1, Files.Free(dir) >> 20);

        bool changed = false;
        try
        {
            // 2. o que vem do disco
            if (import.Count > 0)
            {
                if (first) { changed = true; j.State = "installing"; j.Version = version; }
                j.All.AddRange(Missing(dir, import.Select(i => i[1])));
                j.All.RemoveAll(e => import.Any(i => i[1] == e.Path));
                j.All.AddRange(import.Select(i => new Entry { Kind = i[0] == "D" ? 'X' : 'B', Path = i[1], New = i[3] }));
                j.Write();
                long total = import.Sum(i => long.Parse(i[4])), done = 0;
                for (int k = 0; k < import.Count; ++k)
                {
                    var i = import[k];
                    string made = Files.Fresh(dir, "disc");
                    string sum = disc.Copy(i[2], made, n => { MayStop(); done += n; Step(T.S("copying"), (int)(done * 100 / total)); });
                    if (sum != i[3]) throw new PatchError("baddisc", i[2]);
                    if (i[0] == "D") Files.Point("disc");
                    Directory.CreateDirectory(Path.GetDirectoryName(Files.At(dir, i[1])));
                    Files.Move(made, Files.At(dir, i[1]));
                    if (i[0] == "D") damaged = null;
                    if (k == import.Count / 2) Files.Point("copy");
                }
            }
            // 3. preparar os arquivos novos ao lado
            known.Clear();
            for (int k = 0; k < todo.Count; ++k)
            {
                var i = todo[k];
                MayStop();
                Step(T.S("preparing"), k * 100 / todo.Count);
                Build(i, i[2] == "-" ? null : Original(dir, i[2], i[3], known), Files.Fresh(dir, i[1]));
                if (k == todo.Count / 2) Files.Point("prepare");
            }
            // 4. devolver os originais da versão anterior, anotar o plano e trocar
            changed = true;
            j.State = "installing";
            j.Version = version;
            j.Write();
            Restore(dir, j);
            DropFolders(dir, j);
            Files.Point("restored");
            j.All.RemoveAll(e => e.Kind == 'F');
            j.All.AddRange(Missing(dir, todo.Select(i => i[1])));
            j.All.AddRange(todo.Select(i => new Entry { Kind = 'F', Path = i[1], Old = Files.Hash(Files.At(dir, i[1])), New = i[4] }));
            j.Write();
            Files.Point("planned");
            for (int k = 0; k < todo.Count; ++k)
            {
                string path = todo[k][1];
                Step(T.S("changing"), k * 100 / todo.Count);
                Keep(dir, path);
                if (k == todo.Count / 2) Files.Point("swap");
                Directory.CreateDirectory(Path.GetDirectoryName(Files.At(dir, path)));
                Files.Move(Files.Fresh(dir, path), Files.At(dir, path));
            }
            Files.Point("swapped");
            j.State = "installed";
            j.All.RemoveAll(e => e.Kind == 'B');                                      // o jogo em japonês passa a ser da pessoa: a remoção não o apaga
            j.Write();
        }
        catch (Exception e)
        {
            if (!changed)
            {
                if (j.All.RemoveAll(x => x.Kind == 'X' && !File.Exists(Files.At(dir, x.Path))) > 0) j.Write();     // o jogo segue como estava, só sem o dado do disco
                throw;
            }
            var plan = new Journal(dir);
            Undo(dir, plan);
            throw new PatchError(first || plan.Of("B").Any() ? "undone" : "reverted", Reason(e));       // B: o jogo inteiro veio do disco, e a pasta volta a ficar vazia
        }
        if (!HasDisc(dir)) Notes.Add(DiscWords(dir));
        if (!Opens(dir)) Notes.Add(T.S("letters"));
    }

    public static string Reason(Exception e)
    {
        return e is PatchError ? e.Message : e is UnauthorizedAccessException ? T.S("denied") : string.Format(T.S("error"), e.Message);
    }

    // Cópia de segurança conferida antes de o original sair do lugar
    static void Keep(string dir, string path)
    {
        string live = Files.At(dir, path), safe = Files.Backup(dir, path);
        if (!File.Exists(live)) return;
        Directory.CreateDirectory(Path.GetDirectoryName(safe));
        Files.Delete(safe);
        File.Copy(live, safe);
        var attributes = File.GetAttributes(safe);
        File.SetAttributes(safe, FileAttributes.Normal);
        using (var s = new FileStream(safe, FileMode.Open, FileAccess.ReadWrite)) s.Flush(true);
        File.SetLastWriteTimeUtc(safe, File.GetLastWriteTimeUtc(live));
        File.SetAttributes(safe, attributes);
        if (Files.Hash(safe) != Files.Hash(live)) throw new PatchError("broken", path);
    }

    // Sem a cópia, devolver o original estragaria o jogo: melhor não começar
    static void CheckBackups(string dir, Journal j)
    {
        foreach (var e in j.Of("F").Where(x => x.Old != "-"))
            if (Files.Hash(Files.At(dir, e.Path)) != e.Old && Files.Hash(Files.Backup(dir, e.Path)) != e.Old) throw new PatchError("lost", Path.Combine(Files.Home, "original", e.Path));
    }

    // Devolve os originais. Pode ser repetido e parado em qualquer ponto.
    void Restore(string dir, Journal j)
    {
        int k = 0;
        var mine = j.Of("F").ToList();
        foreach (var e in mine)
        {
            string live = Files.At(dir, e.Path), safe = Files.Backup(dir, e.Path), sum = Files.Hash(live);
            Step(T.S("restoring"), k * 100 / mine.Count);
            if (k++ == mine.Count / 2) Files.Point("restore");
            if (sum == e.Old) { Files.Delete(safe); continue; }
            if (sum != "-" && sum != e.New)                                          // trocado por outra pessoa ou programa depois de nós
            {
                string changed = Path.Combine(dir, Files.Home, "changed", e.Path), aside = changed;
                for (int n = 2; File.Exists(aside); ++n) aside = changed + "." + n;       // a de outra vez também é da pessoa
                Directory.CreateDirectory(Path.GetDirectoryName(aside));
                Files.Move(live, aside);
                Notes.Add(string.Format(T.S("aside"), e.Path, Path.Combine(Files.Home, "changed")));
            }
            if (e.Old == "-") Files.Delete(live); else Files.Move(safe, live);
        }
    }

    // ---------------------------------------------------------------- remover
    void Undo(string dir, Journal j)
    {
        Restore(dir, j);
        foreach (var e in j.Of("XB"))
        {
            string f = Files.At(dir, e.Path), sum = Files.Hash(f);
            if (sum == e.New) Files.Delete(f);
            else if (sum != "-") Notes.Add(string.Format(T.S("kept"), e.Path));
        }
        DropFolders(dir, j);
        j.Delete();
    }

    static void DropFolders(string dir, Journal j)
    {
        foreach (var m in j.Of("M").Select(x => Files.At(dir, x.Path)).Distinct().OrderByDescending(p => p.Length))
            if (Directory.Exists(m) && Files.Empty(m)) Directory.Delete(m);
    }

    // Ajustes na pasta do jogo; saves automáticos e rápidos ao lado dos saves do jogo, na pasta da pessoa (GetUserPath em runtime/common/host.cpp)
    IEnumerable<string> ModFiles(string dir)
    {
        string saves = Path.Combine(Environment.GetEnvironmentVariable("USERPROFILE") ?? "", @"Application Data\FALCOM", Meta("saves"));
        return new[] { "gagharv_runtime.ini", "gagharv_options.ini" }.Select(n => Files.At(dir, n)).Concat(Meta("modsaves").Split('|').Select(n => Path.Combine(saves, n))).Where(File.Exists);
    }

    public bool HasModFiles(string dir) { return dir != "" && ModFiles(dir).Any(); }

    public void Remove(string dir, bool purge)
    {
        dir = Path.GetFullPath(dir);
        Notes.Clear();
        if (!HasPatch(dir)) throw new PatchError("nothing");
        if (new Journal(dir).Alien(Id)) throw new PatchError("alien");
        try
        {
            using (Lock(dir))
            {
                var j = new Journal(dir);
                MustBeClosed(dir, j.Of("FXB").Select(e => e.Path));
                CheckBackups(dir, j);
                j.State = "installing";
                j.Write();
                if (purge) foreach (var f in ModFiles(dir).ToList()) Files.Delete(f);
                foreach (var f in new[] { "gagharv_runtime.log", "gagharv_runtime.log.old", "gagharv_crash.log" }) Files.Delete(Files.At(dir, f));   // só registro
                Undo(dir, j);
            }
        }
        finally { Clean(dir); }
    }
}

static class Bytes
{
    public static byte[] Concat(this byte[] a, MemoryStream b)
    {
        if (b.Length == 0) return a;
        var o = new byte[a.Length + b.Length];
        Buffer.BlockCopy(a, 0, o, 0, a.Length);
        Buffer.BlockCopy(b.GetBuffer(), 0, o, a.Length, (int)b.Length);
        return o;
    }
}

// O DVD do jogo: unidade ou pasta com os arquivos, ou imagem .iso
class Disc
{
    string root, image;
    readonly Dictionary<string, uint[]> files = new Dictionary<string, uint[]>(StringComparer.OrdinalIgnoreCase);  // imagem: setor e tamanho

    public static Disc Open(string path)
    {
        if (Directory.Exists(path)) return new Disc { root = path };
        var d = new Disc { image = path };
        using (var f = File.OpenRead(path))
        {
            byte[] top = null;
            bool joliet = false;                                                      // nomes compridos
            for (uint n = 16; n < 64 && !joliet; ++n)
            {
                var v = Read(f, n, 2048);
                if (Encoding.ASCII.GetString(v, 1, 5) != "CD001" || v[0] == 255) break;
                joliet = v[0] == 2 && v[88] == 0x25 && v[89] == 0x2F;
                if (v[0] == 1 && top == null || joliet) top = v.Skip(156).Take(34).ToArray();
            }
            if (top != null) d.Walk(f, BitConverter.ToUInt32(top, 2), BitConverter.ToUInt32(top, 10), "", joliet, 0);
        }
        return d;
    }

    static byte[] Read(FileStream f, uint first, uint size)
    {
        var o = new byte[size];
        f.Position = (long)first * 2048;
        for (int at = 0, n; at < o.Length && (n = f.Read(o, at, o.Length - at)) > 0;) at += n;
        return o;
    }

    void Walk(FileStream f, uint first, uint size, string folder, bool joliet, int depth)
    {
        if (depth > 8 || size > 1 << 24) return;
        var b = Read(f, first, size);
        for (int p = 0; p + 33 < b.Length;)
        {
            int length = b[p];
            if (length == 0) { p = (p / 2048 + 1) * 2048; continue; }
            if (p + length > b.Length || 33 + b[p + 32] > length) return;
            if (b[p + 32] > 1 || b[p + 33] > 1)
            {
                string name = (joliet ? Encoding.BigEndianUnicode : Encoding.ASCII).GetString(b, p + 33, b[p + 32]).Split(';')[0].TrimEnd('.');
                uint at = BitConverter.ToUInt32(b, p + 2), n = BitConverter.ToUInt32(b, p + 10);
                if ((b[p + 25] & 2) != 0) Walk(f, at, n, folder + name + "\\", joliet, depth + 1); else files[folder + name] = new[] { at, n };
            }
            p += length;
        }
    }

    bool Has(string[] mark)
    {
        uint[] at;
        if (root == null) return files.TryGetValue(mark[2], out at) && at[1] == long.Parse(mark[4]);
        var f = new FileInfo(Path.Combine(root, mark[2]));
        return f.Exists && f.Length == long.Parse(mark[4]);
    }

    // O disco deste jogo em `place`: a imagem, a unidade ou a pasta, ou uma imagem dentro da pasta. Nulo: não está ali.
    public static string Locate(string place, string[] mark)
    {
        try
        {
            if (File.Exists(place)) return Open(place).Has(mark) ? place : null;
            if (!Directory.Exists(place)) return null;
            if (Open(place).Has(mark)) return place;
            return Directory.GetFiles(place, "*.iso").FirstOrDefault(f => Locate(f, mark) != null);
        }
        catch (IOException) { return null; } catch (UnauthorizedAccessException) { return null; }
    }

    // -> soma do que foi copiado
    public string Copy(string path, string to, Action<int> more)
    {
        using (var s = File.OpenRead(image ?? Path.Combine(root, path)))
        using (var sha = new SHA256Cng())
        using (var o = Files.Create(to))
        {
            long size = s.Length;
            if (image != null)
            {
                if (!files.ContainsKey(path)) return null;
                s.Position = files[path][0] * 2048L;
                size = files[path][1];
            }
            var buf = new byte[1 << 20];
            for (int n; size > 0 && (n = s.Read(buf, 0, (int)Math.Min(size, buf.Length))) > 0; size -= n)
            {
                o.Write(buf, 0, n);
                sha.TransformBlock(buf, 0, n, buf, 0);
                more(n);
            }
            sha.TransformFinalBlock(new byte[0], 0, 0);
            o.Flush(true);
            return Files.Hex(sha.Hash);
        }
    }
}

static class T
{
    public static bool Pt = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "pt";
    static readonly Dictionary<string, string[]> t = new Dictionary<string, string[]> {
        { "title", new[] { "Gagharv Trilogy - English version", "Gagharv Trilogy - versão em inglês" } },
        { "intro", new[] { "Mark the games and choose where each one is. The original files are kept and come back when you remove the English version. The saves you make in the game are never touched.",
                           "Marque os jogos e escolha onde está cada um. Os arquivos originais ficam guardados e voltam quando você remove a versão em inglês. Os saves que você faz no jogo nunca são tocados." } },
        { "game", new[] { "Game folder", "Pasta do jogo" } },
        { "disc", new[] { "ISO or DVD", "ISO ou DVD" } },
        { "hasdisc", new[] { "Already copied to the game folder", "Já copiado para a pasta do jogo" } },
        { "browse", new[] { "Folder...", "Pasta..." } },
        { "iso", new[] { "ISO...", "ISO..." } },
        { "dvd", new[] { "DVD...", "DVD..." } },
        { "isofiles", new[] { "Disc images", "Imagens de disco" } },
        { "pickgame", new[] { "Folder of {0}. If the game is not installed yet, choose where to put it.", "Pasta de {0}. Se o jogo ainda não está instalado, escolha onde ele vai ficar." } },
        { "pickdvd", new[] { "DVD drive, or folder with the files of the disc, of {0}", "Unidade de DVD, ou pasta com os arquivos do disco, de {0}" } },
        { "install", new[] { "Install / Update", "Instalar / Atualizar" } },
        { "verify", new[] { "Check", "Conferir" } },
        { "remove", new[] { "Remove", "Remover" } },
        { "lang", new[] { "Português", "English" } },
        { "none", new[] { "Choose the folder of the game. If you only have the disc, choose where the game will be put.",
                          "Escolha a pasta do jogo. Se você só tem o disco, escolha onde o jogo vai ficar." } },
        { "fresh", new[] { "The game is not in this folder yet: it will be copied from the disc. Choose the ISO file or the DVD.",
                           "O jogo ainda não está nesta pasta: ele será copiado do disco. Escolha o arquivo ISO ou o DVD." } },
        { "freshready", new[] { "Ready to install the game from the disc, already in English.", "Pronto para instalar o jogo a partir do disco, já em inglês." } },
        { "missing", new[] { "This folder has other things in it, but not {0}. Choose the folder of the game, or an empty one.",
                             "Esta pasta tem outras coisas, mas não tem {0}. Escolha a pasta do jogo, ou uma vazia." } },
        { "version", new[] { "This version of the game is not known to the installer. Nothing was changed.", "O instalador não conhece esta versão do jogo. Nada foi alterado." } },
        { "alien", new[] { "This folder is of another game of the trilogy. Choose the folder of this one.", "Esta pasta é de outro jogo da trilogia. Escolha a pasta deste." } },
        { "original", new[] { "Original game, ready to install. With the ISO file or the DVD, the game no longer asks for the disc.",
                              "Jogo original, pronto para instalar. Com o arquivo ISO ou o DVD, o jogo para de pedir o disco." } },
        { "installed", new[] { "The English version is installed.", "A versão em inglês está instalada." } },
        { "other", new[] { "Another version of the translation is installed. Press Install to update it.", "Outra versão da tradução está instalada. Aperte Instalar para atualizar." } },
        { "interrupted", new[] { "An installation was interrupted. Press Install to finish it, or Remove to undo it.",
                                 "Uma instalação foi interrompida. Aperte Instalar para terminar, ou Remover para desfazer." } },
        { "checking", new[] { "Checking the files...", "Conferindo os arquivos..." } },
        { "copying", new[] { "Copying from the disc...", "Copiando do disco..." } },
        { "preparing", new[] { "Preparing the new files...", "Preparando os arquivos novos..." } },
        { "restoring", new[] { "Putting the original files back...", "Devolvendo os arquivos originais..." } },
        { "changing", new[] { "Changing the files...", "Trocando os arquivos..." } },
        { "stopping", new[] { "Stopping...", "Parando..." } },
        { "doneinstall", new[] { "Done. The English version is installed.", "Pronto. A versão em inglês está instalada." } },
        { "doneremove", new[] { "Done. The game is as it was before the English version.", "Pronto. O jogo está como era antes da versão em inglês." } },
        { "doneverify", new[] { "Everything is right: all the files are the ones of this version.", "Tudo certo: todos os arquivos são os desta versão." } },
        { "different", new[] { "Files that are not as installed: {0} ({1}). Install again to repair them.{2}", "Arquivos diferentes dos instalados: {0} ({1}). Instale de novo para consertar.{2}" } },
        { "stilldvd", new[] { "The game still asks for the DVD. To play without it, choose the ISO file or the DVD and install again.",
                              "O jogo ainda pede o DVD. Para jogar sem ele, escolha o arquivo ISO ou o DVD e instale de novo." } },
        { "baddata", new[] { "The file {0}, copied from the disc, is damaged. Choose the ISO file or the DVD and install again.",
                             "O arquivo {0}, copiado do disco, está estragado. Escolha o arquivo ISO ou o DVD e instale de novo." } },
        { "letters", new[] { "This game does not open from a folder with foreign letters in its path. Move it to one like C:\\Games.",
                             "Este jogo não abre de uma pasta com letras estrangeiras no caminho. Leve-o para uma como C:\\Jogos." } },
        { "aside", new[] { "{0} had been changed after the installation: your version is in {1}.", "{0} tinha sido alterado depois da instalação: a sua versão está em {1}." } },
        { "kept", new[] { "{0} was changed after the installation and stays in the folder.", "{0} foi alterado depois da instalação e continua na pasta." } },
        { "unknown", new[] { "The file {0} is not the original one of the version the installer knows. Nothing was changed.",
                             "O arquivo {0} não é o original da versão que o instalador conhece. Nada foi alterado." } },
        { "absent", new[] { "The file {0} is missing from the game. Install the game again from the disc. Nothing was changed.",
                            "Falta o arquivo {0} no jogo. Instale o jogo de novo a partir do disco. Nada foi alterado." } },
        { "broken", new[] { "The file {0} did not come out as expected.", "O arquivo {0} não saiu como esperado." } },
        { "baddisc", new[] { "The file {0} of the disc is damaged or from another edition.", "O arquivo {0} do disco está estragado ou é de outra edição." } },
        { "nodisc", new[] { "The disc of {0} was not found in {1}. Nothing was changed.", "O disco de {0} não foi achado em {1}. Nada foi alterado." } },
        { "needdisc", new[] { "{0} is not installed in this folder. Choose its ISO file or DVD to install it.", "{0} não está instalado nesta pasta. Escolha o arquivo ISO ou o DVD dele para instalar." } },
        { "nothing", new[] { "The English version is not installed in this folder.", "A versão em inglês não está instalada nesta pasta." } },
        { "lost", new[] { "The kept original {0} is missing or damaged, and going on without it would spoil the game. Nothing was changed.",
                          "O original guardado {0} sumiu ou está estragado, e continuar sem ele estragaria o jogo. Nada foi alterado." } },
        { "running", new[] { "The file {0} is in use. Close the game and try again. Nothing was changed.", "O arquivo {0} está em uso. Feche o jogo e tente de novo. Nada foi alterado." } },
        { "twice", new[] { "Another copy of this program is working in this folder.", "Outra cópia deste programa está trabalhando nesta pasta." } },
        { "space", new[] { "There is not enough room on the disk: {0} MB are needed and {1} MB are free. Nothing was changed.",
                           "Falta espaço no disco: são precisos {0} MB e há {1} MB livres. Nada foi alterado." } },
        { "long", new[] { "The path of this folder is too long for the game. Choose a shorter one. Nothing was changed.",
                          "O caminho desta pasta é longo demais para o jogo. Escolha um mais curto. Nada foi alterado." } },
        { "stopped", new[] { "You asked to stop.", "Você pediu para parar." } },
        { "undone", new[] { "It was not installed, and the folder is as it was before. {0}", "Não foi instalado, e a pasta está como era antes. {0}" } },
        { "reverted", new[] { "It was not updated, and the game went back to the original, in Japanese. {0}", "Não foi atualizado, e o jogo voltou ao original, em japonês. {0}" } },
        { "denied", new[] { "Windows does not let this program change this folder. Choose another folder, or right-click this program and choose \"Run as administrator\".",
                            "O Windows não deixa este programa mudar esta pasta. Escolha outra pasta, ou clique neste programa com o botão direito e escolha \"Executar como administrador\"." } },
        { "error", new[] { "Windows answered: {0}", "O Windows respondeu: {0}" } },
        { "purge", new[] { "Also delete the automatic saves, the quick saves and the settings of the menu?\n\nYes: delete them.\nNo: keep them.\n\nThe saves you made in the game stay in both cases.",
                           "Apagar também os saves automáticos, os saves rápidos e os ajustes do menu?\n\nSim: apagar.\nNão: manter.\n\nOs saves que você fez no jogo ficam nos dois casos." } } };
    public static string S(string k) { return t[k][Pt ? 1 : 0]; }
}

// As linhas de um jogo na janela
class Card
{
    public Game Game;
    public string Disc = "", Status = "none", Text;                                   // Text: o fim do último trabalho; nulo, a situação da pasta
    public bool Failed;
    public readonly CheckBox On = new CheckBox();
    public readonly Label FolderName = new Label(), DiscName = new Label();
    public readonly TextBox Dir = new TextBox { ReadOnly = true }, DiscBox = new TextBox { ReadOnly = true },
        Said = new TextBox { ReadOnly = true, Multiline = true, BorderStyle = BorderStyle.None, TabStop = false };
    public readonly Button Pick = new Button(), Iso = new Button(), Dvd = new Button();

    public bool Can(string what)
    {
        if (!On.Checked) return false;
        if (what == "install") return Status == "fresh" ? Disc != "" : Status != "none" && Status != "missing" && Status != "version" && Status != "alien";
        return Game.HasPatch(Dir.Text) && Status != "alien" && (what == "remove" || Status != "interrupted");       // remover, mesmo que outro programa tenha trocado o jogo depois
    }

    public void Look() { try { Status = Game.Status(Dir.Text); } catch (Exception e) { Status = "missing"; Text = Game.Reason(e); Failed = true; } }

    public void Words(bool busy)
    {
        FolderName.Text = T.S("game");
        DiscName.Text = T.S("disc");
        Pick.Text = T.S("browse");
        Iso.Text = T.S("iso");
        Dvd.Text = T.S("dvd");
        bool has = Game.HasDisc(Dir.Text);
        DiscBox.Text = has ? T.S("hasdisc") : Disc;
        Dir.AccessibleName = Game.Short + ", " + FolderName.Text;
        DiscBox.AccessibleName = Game.Short + ", " + DiscName.Text;
        foreach (var box in new[] { Dir, DiscBox }) { box.Select(box.Text.Length, 0); box.ScrollToCaret(); }     // caminho comprido: o fim é o que distingue
        On.Enabled = Pick.Enabled = !busy;
        Iso.Enabled = Dvd.Enabled = DiscBox.Enabled = !busy && !has;
        Said.ForeColor = Text != null && Failed ? Color.FromArgb(160, 0, 0) : SystemColors.WindowText;
        Said.Text = Text ?? string.Format(T.S(Status == "fresh" && Disc != "" ? "freshready" : Status), Game.Meta("exe")) + (Status == "installed" && !has ? "\r\n" + Game.DiscWords(Dir.Text) : "")
            + (Game.Opens(Dir.Text) ? "" : "\r\n" + T.S("letters"));
        Said.ScrollBars = TextRenderer.MeasureText(Said.Text, Said.Font, new Size(Said.Width, 9999), TextFormatFlags.WordBreak).Height > Said.Height ? ScrollBars.Vertical : ScrollBars.None;   // erro do Windows com caminho enorme
    }
}

class Window : Form
{
    readonly Label intro = new Label(), phase = new Label();
    readonly Button install = new Button(), verify = new Button(), remove = new Button(), lang = new Button();
    public readonly List<Card> Cards = new List<Card>();
    readonly ProgressBar bar = new ProgressBar();
    readonly ToolTip tip = new ToolTip();
    readonly float scale;
    public bool busy;

    public Window(float dpi)
    {
        using (var g = CreateGraphics()) scale = dpi > 0 ? dpi : g.DpiX / 96;          // medidas para 96 dpi
        int tall = 60 + 158 * Game.All.Count + 90;
        if (dpi == 0) scale = Math.Min(scale, Screen.PrimaryScreen.WorkingArea.Height / (tall + 40f));       // tela baixa com ampliação grande: tudo tem de caber
        AutoScaleMode = AutoScaleMode.None;
        Font = new Font("Segoe UI", 12f * scale, GraphicsUnit.Pixel);
        ClientSize = new Size(N(640), N(tall));
        int y = 14;
        Put(intro, 16, y, 608, 34, "stretch"); y += 46;
        foreach (var game in Game.All)
        {
            var c = new Card { Game = game };
            Cards.Add(c);
            Put(new Label { BorderStyle = BorderStyle.Fixed3D }, 16, y, 608, 2, "stretch"); y += 8;
            c.On.Font = new Font(Font, FontStyle.Bold);
            c.On.Text = game.Title;
            Put(c.On, 16, y, 608, 22, "stretch"); y += 25;
            Put(c.FolderName, 34, y + 4, 86, 18, "");
            Put(c.Dir, 122, y + 1, 402, 24, "stretch");
            Put(c.Pick, 532, y, 92, 26, "follow"); y += 30;
            Put(c.DiscName, 34, y + 4, 86, 18, "");
            Put(c.DiscBox, 122, y + 1, 304, 24, "stretch");
            Put(c.Iso, 434, y, 92, 26, "follow");
            Put(c.Dvd, 532, y, 92, 26, "follow"); y += 32;
            Put(c.Said, 34, y, 590, 60, "stretch"); y += 63;
            c.Said.BackColor = BackColor;
            c.On.CheckedChanged += delegate { Buttons(); };
            c.Pick.Click += delegate { PickGame(c); };
            c.Iso.Click += delegate { PickIso(c); };
            c.Dvd.Click += delegate { PickDvd(c); };
        }
        Put(bar, 16, y, 608, 14, "stretch"); y += 18;
        Put(phase, 16, y, 608, 18, "stretch"); y += 26;
        Put(lang, 16, y, 100, 30, "");
        Put(remove, 266, y, 100, 30, "follow");
        Put(verify, 374, y, 100, 30, "follow");
        Put(install, 482, y, 142, 30, "follow");
        MinimumSize = Size;
        MaximumSize = new Size(9999, Height);
        StartPosition = FormStartPosition.CenterScreen;
        AcceptButton = install;
        install.Click += delegate { Run("install", false); };
        verify.Click += delegate { Run("verify", false); };
        remove.Click += delegate { AskRemove(); };
        lang.Click += delegate { T.Pt = !T.Pt; foreach (var c in Cards) c.Text = null; Words(); };
        FormClosing += (s, e) => { if (!busy) return; e.Cancel = Game.Stop = true; phase.Text = T.S("stopping"); };   // no meio da troca o jogo ficaria pela metade
        Words();
    }

    // Procura os jogos e os discos que já estão à mão
    public void Start(string dir)
    {
        string dvd = DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.CDRom && d.IsReady).Select(d => d.Name).FirstOrDefault();
        foreach (var c in Cards)
        {
            c.Dir.Text = dir != null && c.Game.Holds(dir) ? dir : c.Game.Find();
            c.On.Checked = c.Dir.Text != "";
            if (dvd != null) c.Disc = Disc.Locate(dvd, c.Game.Mark) ?? "";
            c.Look();
        }
        Words();
    }

    int N(int v) { return (int)Math.Round(v * scale); }

    // stretch: estica com a janela; follow: acompanha a borda direita
    void Put(Control c, int x, int y, int w, int h, string how)
    {
        c.SetBounds(N(x), N(y), N(w), N(h));
        int inside = c is Button ? 1 : c is Label && ((Label)c).BorderStyle == BorderStyle.None ? N(2) : c is TextBox && ((TextBox)c).Multiline ? N(3) : 0;    // folga que o Windows deixa antes do texto ou da borda
        c.SetBounds(c.Left - inside, c.Top, c.Width + 2 * inside, c.Height);
        c.Anchor = AnchorStyles.Top | (how == "follow" ? AnchorStyles.Right : how == "stretch" ? AnchorStyles.Left | AnchorStyles.Right : AnchorStyles.Left);
        Controls.Add(c);
    }

    public void Words()
    {
        Text = T.S("title");
        intro.Text = T.S("intro");
        install.Text = T.S("install");
        verify.Text = T.S("verify");
        remove.Text = T.S("remove");
        lang.Text = T.S("lang");
        foreach (var c in Cards)
        {
            c.Words(busy);
            tip.SetToolTip(c.Dir, c.Dir.Text);
            tip.SetToolTip(c.DiscBox, c.DiscBox.Text);
        }
        Buttons();
    }

    void Buttons()
    {
        install.Enabled = !busy && Cards.Any(c => c.Can("install"));
        verify.Enabled = !busy && Cards.Any(c => c.Can("verify"));
        remove.Enabled = !busy && Cards.Any(c => c.Can("remove"));
        lang.Enabled = !busy;
        if (!busy) { phase.Text = ""; bar.Value = 0; }
    }

    public void Busy(string text, int percent) { busy = true; Words(); phase.Text = text; bar.Value = percent; }
    public void Idle() { busy = false; Words(); }

    void Changed(Card c)
    {
        c.Text = null;
        c.Look();
        Words();
    }

    void PickGame(Card c)
    {
        using (var d = new FolderBrowserDialog { Description = string.Format(T.S("pickgame"), c.Game.Title), SelectedPath = c.Dir.Text })
        {
            if (d.ShowDialog(this) != DialogResult.OK) return;
            c.Dir.Text = c.Game.Folder(d.SelectedPath);
            c.On.Checked = true;
            Changed(c);
        }
    }

    void PickIso(Card c)
    {
        using (var d = new OpenFileDialog { Title = c.Game.Title, Filter = T.S("isofiles") + " (*.iso)|*.iso" })
            if (d.ShowDialog(this) == DialogResult.OK) TakeDisc(c, d.FileName, Path.GetDirectoryName(d.FileName));
    }

    void PickDvd(Card c)
    {
        using (var d = new FolderBrowserDialog { Description = string.Format(T.S("pickdvd"), c.Game.Title), SelectedPath = c.Disc, ShowNewFolderButton = false })
            if (d.ShowDialog(this) == DialogResult.OK) TakeDisc(c, d.SelectedPath, d.SelectedPath);
    }

    // As imagens costumam ficar juntas: a pasta desta serve aos outros jogos que ainda não têm disco
    public void TakeDisc(Card c, string place, string beside)
    {
        string found = Disc.Locate(place, c.Game.Mark);
        if (found != null) c.Disc = found;
        foreach (var other in Cards.Where(o => o != c && o.Disc == "")) other.Disc = Disc.Locate(beside, other.Game.Mark) ?? "";
        c.On.Checked = true;
        Changed(c);
        if (found != null) return;
        c.Failed = true;
        c.Text = string.Format(T.S("nodisc"), c.Game.Short, place);
        Words();
    }

    void AskRemove()
    {
        var answer = DialogResult.No;
        if (Cards.Any(c => c.Can("remove") && c.Game.HasModFiles(c.Dir.Text)))
            answer = MessageBox.Show(this, T.S("purge"), Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2);
        if (answer != DialogResult.Cancel) Run("remove", answer == DialogResult.Yes);
    }

    public void Run(string what, bool purge)
    {
        var todo = Cards.Where(c => c.Can(what)).Select(c => new { Card = c, Dir = c.Dir.Text, c.Disc }).ToList();
        foreach (var x in todo) { x.Card.Text = "..."; x.Card.Failed = false; }
        Game.Stop = false;
        Busy("", 0);
        ThreadPool.QueueUserWorkItem(delegate
        {
            foreach (var x in todo)
            {
                Game.Step = (text, percent) => BeginInvoke((Action)delegate { if (!Game.Stop) phase.Text = x.Card.Game.Short + ": " + text; bar.Value = Math.Min(100, percent); });
                string said;
                bool bad = false;
                try { said = Game.Stop ? T.S("stopped") : Program.Do(x.Card.Game, what, x.Dir, x.Disc, purge); }
                catch (Exception e) { said = Game.Reason(e); bad = true; }
                BeginInvoke((Action)delegate { x.Card.Look(); x.Card.Text = said; x.Card.Failed = bad; x.Card.Words(true); });
            }
            BeginInvoke((Action)delegate { Idle(); todo[0].Card.Said.Focus(); todo[0].Card.Said.Select(0, 0); });      // quem usa leitor de tela ouve o resultado
        });
    }
}

static class Program
{
    // O que dizer no fim; erro vira exceção
    public static string Do(Game game, string what, string dir, string disc, bool purge)
    {
        if (what == "install") game.Install(dir, disc);
        if (what == "remove") game.Remove(dir, purge);
        if (what != "verify") return string.Join("\r\n", new[] { T.S("done" + what) }.Concat(game.Notes));
        var bad = game.Verify(dir);
        string disk = game.HasDisc(dir) ? "" : "\r\n" + game.DiscWords(dir);
        if (bad.Count > 0) throw new PatchError("different", bad.Count, string.Join(", ", bad.Take(3)) + (bad.Count > 3 ? "..." : ""), disk);
        return T.S("doneverify") + disk;
    }

    public static void Say(string text)
    {
        var b = Encoding.UTF8.GetBytes(text + "\r\n");
        using (var o = Console.OpenStandardOutput()) o.Write(b, 0, b.Length);
    }

    // Setup.exe [/install | /verify | /remove] /quiet [/game ed3|ed4|ed5] [/disc iso, unidade ou pasta] [/purge] [/lang en|pt] pasta
    // Sai com 0 se deu certo, 1 se não. Sem /quiet, abre a janela.
    [STAThread]
    static int Main(string[] a)
    {
        string what = null, dir = null, disc = null, id = null;
        bool quiet = false, purge = false;
        for (int i = 0; i < a.Length; ++i)
        {
            string k = a[i].ToLowerInvariant();
            if (k == "/install" || k == "/verify" || k == "/remove") what = k.Substring(1);
            else if (k == "/quiet") quiet = true;
            else if (k == "/purge") purge = true;
            else if (k == "/disc" && i + 1 < a.Length) disc = a[++i];
            else if (k == "/game" && i + 1 < a.Length) id = a[++i].ToLowerInvariant();
            else if (k == "/lang" && i + 1 < a.Length) T.Pt = a[++i].ToLowerInvariant() == "pt";
            else if (!k.StartsWith("/") && dir == null) dir = a[i];
            else { Say("? " + a[i]); return 1; }
        }
        if (quiet)
            try
            {
                var game = dir == null || what == null ? null : Game.All.Find(g => id == null ? g.Holds(dir) : g.Id == id);
                if (game == null) { Say("/install | /verify | /remove, /quiet, /game ed3 | ed4 | ed5, folder"); return 1; }
                Say(Do(game, what, dir, disc, purge));
                return 0;
            }
            catch (Exception e) { Say(Game.Reason(e)); return 1; }
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        var w = new Window(0);
        w.Shown += delegate { w.Start(dir); };
        Application.Run(w);
        return 0;
    }
}
