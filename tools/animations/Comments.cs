using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Morgenhain {
    sealed class ClipEdit {
        public int Level, Direction;
        public string Clip;
        public int[] Frames;
    }

    sealed class ChangeReport {
        public string[] Files;
        public List<ClipEdit> Clips=new List<ClipEdit>();
        // Only the clip names and frame numbers belong in the notebook.
        internal readonly Dictionary<string,HashSet<System.Windows.Int32Rect>> cells=
            new Dictionary<string,HashSet<System.Windows.Int32Rect>>(StringComparer.OrdinalIgnoreCase);
        public void Match(Catalog catalog,string id) {
            var actor=catalog.All.FirstOrDefault(f=>f.Id==id);
            if(actor==null||cells.Count==0)return;
            for(int l=1;l<=actor.Levels;l++)for(int d=0;d<(actor.Directions==8?5:1);d++)
                foreach(var clip in actor.Get(l,d)) {
                    var edited=Enumerable.Range(0,clip.Value.Length).Where(i=>{
                        var frame=clip.Value[i];
                        HashSet<System.Windows.Int32Rect> rects;
                        return cells.TryGetValue(catalog.Relative(frame.Sheet),out rects)&&rects.Contains(frame.Rect);
                    }).ToArray();
                    if(edited.Length>0)Clips.Add(new ClipEdit{Level=actor.Ranks[l-1],Direction=d,Clip=clip.Key,Frames=edited});
                }
            cells.Clear();
        }
    }

    sealed class Note {
        public string Id, Thread, Created, Figure, Name, Clip, Next, Message, Context, Status, Detail, Fork;
        public string SessionId, Finished;
        public ChangeReport Changes;
        public List<string> Updates=new List<string>();
        public void AddUpdate(string text) {
            if(Updates.Count>=60)Updates.RemoveAt(0);
            Updates.Add(DateTime.Now.ToString("HH:mm:ss")+"   "+text);
        }
        public const string Queued="Wartet", Working="In Bearbeitung", Updated="Aktualisiert", Unchanged="Keine Änderung";
        public const string Failed="Fehlgeschlagen", Unknown="Status unklar";
        public int Level, Direction, Position, Cut;
        public double PinX=-1,PinY=-1;
        public Note AtFormerRank() {
            var copy=(Note)MemberwiseClone();
            copy.Level+=3;
            return copy;
        }
        public string Prompt(string root) {
            return "Bearbeite nur den folgenden neuen Kommentar im Spielprojekt \""+root+"\". Beachte dort AGENTS.md. "+
                "Dies ist eine private Arbeitskopie. Arbeite nur darin, ohne Git. Ändere in gemeinsamen Spritesheets ausschließlich die Bilder der genannten Figur. "+
                "Lege Hilfsskripte, temporäre Exporte und Prüfdateien in scratch ab. "+
                "Bei Grafiken und Animationen ist pixelart Pflicht. Gib bei längeren Arbeiten kurze deutsche Zwischenmeldungen zu Fortschritt und Prüfungen. "+
                "Nur die Schlussantwort folgt dem vorgegebenen Format mit einer kurzen deutschen Zusammenfassung. "+
                "updated nur nach erfolgreich geprüfter Änderung, file ist der relative Pfad einer aktualisierten Datei. "+
                "Bei erfolgreicher Prüfung ohne Änderung unchanged, bei Fehlern oder Rückfragen blocked, file dann leer.\n\n"+
                "Kommentar aus Morgenhain · Animationsansicht\n"+Context+"\n\n"+Message;
        }
    }

    sealed class Chat {
        public string Root, Thread, Exe;
        internal string Scratch {get;set;}
        public static Chat Open(string directory,string root,string[] args) {
            var path=Path.Combine(directory,"chat.json");
            var json=new JavaScriptSerializer();
            if(args.Length==3 && args[0]=="--bind") {
                var c=new Chat {Root=root,Thread=Guid.Parse(args[1]).ToString(),Exe=Path.GetFullPath(args[2])};
                if(!File.Exists(c.Exe)||!String.Equals(Path.GetFileName(c.Exe),"codex.exe",StringComparison.OrdinalIgnoreCase))
                    throw new FileNotFoundException("codex.exe fehlt.");
                File.WriteAllText(path,json.Serialize(c));
                return c;
            }
            if(!File.Exists(path))return new Chat();
            var old=json.Deserialize<Chat>(File.ReadAllText(path));
            return String.Equals(old.Root,root,StringComparison.OrdinalIgnoreCase)?old:new Chat();
        }
        public void Process(Note n,Action<string,string,string> save,Func<string,bool> confirm=null,Action<string,bool> progress=null,
            Dictionary<string,HashSet<System.Windows.Int32Rect>> regions=null) {
            if(!File.Exists(Exe))throw new FileNotFoundException("Codex ist nicht installiert oder wurde verschoben.");
            using(var work=new ForkWorkspace(Root,regions,Scratch))
            using(var codex=new Codex(this,confirm,progress)) {
                try {codex.Run(this,n,save,work);}
                catch(Exception ex) {
                    if(work.Keep) {
                        string detail=ex.Message+"\nArbeitskopie behalten · "+work.Root;
                        if(ex is TimeoutException)throw new TimeoutException(detail,ex);
                        throw new IOException(detail,ex);
                    }
                    throw;
                }
            }
        }

    }

    sealed class Notebook {
        public readonly List<Note> Notes=new List<Note>();
        public readonly string DirectoryPath;
        readonly JavaScriptSerializer json=new JavaScriptSerializer();
        public Notebook(string directory) {
            DirectoryPath=directory;Directory.CreateDirectory(directory);
            foreach(string path in Directory.GetFiles(directory,"*.json")) {
                var note=json.Deserialize<Note>(File.ReadAllText(path));
                if(Path.GetFileName(path)!=Guid.Parse(note.Id).ToString()+".json")throw new InvalidDataException(path);
                if(note.Status=="Versand läuft"||note.Status==Note.Working)note.Status=Note.Unknown;
                if(note.Status==Note.Queued)note.Status="Nicht versandt";
                Notes.Add(note);
            }
            Notes.Sort((a,b)=>String.CompareOrdinal(b.Created,a.Created));
        }
        public void Store(Note n) {
            var dest=Path.Combine(DirectoryPath,Guid.Parse(n.Id).ToString()+".json");
            var temp=dest+".tmp";
            File.WriteAllText(temp,json.Serialize(n),new UTF8Encoding(false));
            if(File.Exists(dest))File.Replace(temp,dest,null);else File.Move(temp,dest);
            if(!Notes.Contains(n))Notes.Insert(0,n);
        }
    }
}
