using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Web.Script.Serialization;

namespace Morgenhain {
    sealed class Note {
        public string Id, Thread, Created, Figure, Name, Clip, Next, Message, Context, Status, Detail;
        public int Level, Direction, Position, Cut;
        public double PinX=-1,PinY=-1;
        public string Prompt() {
            return "Kommentar aus Morgenhain · Animationsansicht\n"+Context+"\n\n"+Message;
        }
    }

    sealed class Chat {
        public string Root, Thread, Exe;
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
        // Quote one literal Windows argument, including any slashes before quotes.
        // No interpreter, shell expansion or command templates are involved.
        static string Arg(string value) {
            var b=new StringBuilder("\"");
            int slashes=0;
            foreach(char c in value) {
                if(c=='\\'){slashes++;continue;}
                b.Append('\\',c=='"'?2*slashes+1:slashes);
                b.Append(c);slashes=0;
            }
            return b.Append('\\',slashes*2).Append('"').ToString();
        }
        public string Enqueue(Note n) {
            if(String.IsNullOrEmpty(Thread)||Thread!=n.Thread)throw new InvalidOperationException("Kein passender Chat verbunden.");
            if(!File.Exists(Exe))throw new FileNotFoundException("Codex ist nicht installiert oder wurde verschoben.");
            var info=new ProcessStartInfo {
                FileName=Exe, WorkingDirectory=Path.GetDirectoryName(Exe),UseShellExecute=false,
                RedirectStandardOutput=true,RedirectStandardError=true,RedirectStandardInput=true,
                StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8,CreateNoWindow=true,
                Arguments="queue --thread "+Arg(Guid.Parse(Thread).ToString())+" --resume --message "+Arg(n.Prompt())
            };
            using(var p=Process.Start(info)) {
                p.StandardInput.Close();
                var stdout=p.StandardOutput.ReadToEndAsync();
                var stderr=p.StandardError.ReadToEndAsync();
                if(!p.WaitForExit(30000)){
                    try{p.Kill();}catch(InvalidOperationException){}
                    throw new TimeoutException("Codex antwortet nicht. Vor erneutem Versand im Chat prüfen.");
                }
                var answer=(stderr.Result+"\n"+stdout.Result).Trim();
                if(p.ExitCode!=0) throw new InvalidOperationException(answer.Length>0?answer:"Codex meldet Fehler "+p.ExitCode);
                return answer;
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
                if(note.Status=="Versand läuft")note.Status="Status unklar";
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
