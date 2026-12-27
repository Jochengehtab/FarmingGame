using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;
using Json = System.Collections.Generic.Dictionary<string,object>;

namespace Morgenhain {
    // One private stdio connection for one comment. Only the server can supply
    // the fork ID. Neither the text nor a stored note is ever a delete target.
    sealed class Codex : IDisposable {
        readonly Process server;
        readonly StreamWriter input;
        readonly JavaScriptSerializer json=new JavaScriptSerializer {MaxJsonLength=32*1024*1024};
        int serial;
        string child,turnId,answer;
        Json finished;
        const string Model="gpt-6.3-astra", Effort="medium";

        readonly Func<string,bool> confirm;
        public Codex(Chat chat,Func<string,bool> confirm) {
            this.confirm=confirm;
            var info=new ProcessStartInfo {
                FileName=chat.Exe,Arguments="app-server --stdio",WorkingDirectory=chat.Root,
                UseShellExecute=false,CreateNoWindow=true,RedirectStandardInput=true,
                RedirectStandardOutput=true,RedirectStandardError=true,
                StandardOutputEncoding=Encoding.UTF8,StandardErrorEncoding=Encoding.UTF8
            };
            server=Process.Start(info);
            server.BeginErrorReadLine();
            input=new StreamWriter(server.StandardInput.BaseStream,new UTF8Encoding(false)){AutoFlush=true};
        }
        public void Dispose() {
            try {input.Dispose();} catch(IOException) {}
            try {if(!server.WaitForExit(3000))server.Kill();} catch(InvalidOperationException) {}
            server.Dispose();
        }
        static string Str(Json obj,string key) {
            object v;
            return obj!=null && obj.TryGetValue(key,out v)?v as string:null;
        }
        static Json Map(Json obj,string key) {
            object v;
            return obj!=null && obj.TryGetValue(key,out v)?v as Json:null;
        }
        void Send(object message) {input.WriteLine(json.Serialize(message));}

        Json Read(TimeSpan timeout) {
            var line=server.StandardOutput.ReadLineAsync();
            if(timeout<=TimeSpan.Zero||!line.Wait(timeout))throw new TimeoutException("Codex antwortet nicht mehr.");
            if(line.Result==null)throw new IOException("Verbindung zu Codex beendet.");
            var packet=json.Deserialize<Json>(line.Result);
            if(packet==null)throw new InvalidDataException("Leere Codex-Antwort.");
            if(packet.ContainsKey("method") && packet.ContainsKey("id")) {
                // A command can only be approved once, explicitly, for the current turn.
                var p=Map(packet,"params");
                var cmd=Str(p,"command");
                if(confirm!=null && turnId!=null && Str(packet,"method")=="item/commandExecution/requestApproval"
                    && Str(p,"threadId")==child && Str(p,"turnId")==turnId && !String.IsNullOrWhiteSpace(cmd)) {
                    var question=(Str(p,"reason")??"Codex benötigt eine Freigabe.")+"\n\n"+Str(p,"cwd")+"\n"+cmd;
                    var decision=confirm(question)?"accept":"decline";
                    Send(new {id=packet["id"],result=new {decision}});
                    return new Json();
                }
                Send(new {id=packet["id"],error=new {code=-32601,message="No interactive approval available"}});
                throw new InvalidOperationException("Codex braucht eine Eingabe. "+Str(packet,"method"));
            }
            return packet;
        }
        Json Call(string method,object args) {
            int id=++serial;
            Send(new {id,method,@params=args});
            var clock=Stopwatch.StartNew();
            while(true) {
                var response=Read(TimeSpan.FromMinutes(2)-clock.Elapsed);
                if(!response.ContainsKey("id")||!Equals(response["id"],id))continue;
                var error=Map(response,"error");
                if(error!=null)throw new InvalidOperationException(method+" · "+Str(error,"message"));
                var result=Map(response,"result");
                if(result==null)throw new InvalidDataException("Fehlende Antwort auf "+method);
                return result;
            }
        }
        void Message(Json item) {
            string phase=Str(item,"phase");
            if(Str(item,"type")=="agentMessage" && (phase==null||phase=="final_answer"))
                answer=Str(item,"text");
        }
        Json Result() {
            while(finished==null) {
                var notification=Read(TimeSpan.FromHours(1));
                var p=Map(notification,"params");
                if(Str(p,"threadId")!=child)continue;
                switch(Str(notification,"method")) {
                    case "item/completed":
                        if(Str(p,"turnId")==turnId)Message(Map(p,"item"));
                        break;
                    case "turn/completed":
                        var turn=Map(p,"turn");
                        if(Str(turn,"id")==turnId)finished=turn;
                        break;
                }
            }
            if(Str(finished,"status")!="completed" || Map(finished,"error")!=null)
                throw new InvalidOperationException(Str(Map(finished,"error"),"message")??"Bearbeitung abgebrochen.");
            object items;
            if(finished.TryGetValue("items",out items) && items is System.Collections.IList)
                foreach(var item in (System.Collections.IList)items)Message(item as Json);
            if(String.IsNullOrWhiteSpace(answer))throw new InvalidDataException("Codex hat kein Ergebnis gemeldet.");
            return json.Deserialize<Json>(answer);
        }

        static readonly object Output=new {
            type="object",additionalProperties=false,required=new[]{"status","summary","file"},
            properties=new {
                status=new {type="string",@enum=new[]{"updated","unchanged","blocked"}},
                summary=new {type="string"},file=new {type="string"}
            }
        };
        static bool Changed(string root,string file,DateTime since) {
            if(String.IsNullOrWhiteSpace(file))return false;
            var path=Path.GetFullPath(Path.Combine(root,file));
            return path.StartsWith(root.TrimEnd('\\')+"\\",StringComparison.OrdinalIgnoreCase)
                && File.Exists(path) && File.GetLastWriteTimeUtc(path)>=since;
        }
        bool Matches(Json thread,string parent) {
            return Str(thread,"id")==child && Str(thread,"forkedFromId")==parent
                && child!=parent && Guid.Parse(child)!=Guid.Empty;
        }
        void Delete(string parent) {
            var request=new {threadId=child};
            var current=Map(Call("thread/read",request),"thread");
            if(!Matches(current,parent)||Str(Map(current,"status"),"type")!="idle")
                throw new InvalidOperationException("Fork nicht eindeutig oder noch aktiv.");
            var last=Call("thread/turns/list",new {threadId=child,limit=1,sortDirection="desc"});
            var turns=last["data"] as System.Collections.IList;
            if(turns==null||turns.Count!=1||Str(turns[0] as Json,"id")!=turnId)
                throw new InvalidOperationException("Der Fork hat einen anderen letzten Auftrag.");
            Call("thread/delete",request);
        }

        public void Run(Chat chat,Note note,Action<string,string,string> save) {
            string parent=Guid.Parse(chat.Thread).ToString();
            if(note.Thread!=parent)throw new InvalidOperationException("Kein passender Chat verbunden.");
            Call("initialize",new {clientInfo=new {name="morgenhain_studio",title="Morgenhain",version="2.0"}});
            Send(new {method="initialized"});
            // The bound chat can supply project-local tools such as pixelart.
            var source=Map(Call("thread/read",new {threadId=parent,includeTurns=false}),"thread");
            if(Str(source,"id")!=parent)throw new InvalidDataException("Der verbundene Hauptchat fehlt.");
            string cwd=Str(source,"cwd");
            if(String.IsNullOrEmpty(cwd)||!File.Exists(Path.Combine(cwd,".codex","config.toml")))cwd=chat.Root;
            var config=new Json {{"model_reasoning_effort",Effort}};
            if(!String.Equals(cwd,chat.Root,StringComparison.OrdinalIgnoreCase))
                config["sandbox_workspace_write"]=new {writable_roots=new[]{chat.Root}};
            var fork=Call("thread/fork",new {
                threadId=parent,cwd,model=Model,excludeTurns=true,sandbox="workspace-write",config
            });
            var thread=Map(fork,"thread");
            child=Guid.Parse(Str(thread,"id")).ToString();
            if(!Matches(thread,parent))throw new InvalidDataException("Ungültiger Fork. Hauptchat bleibt unberührt.");
            save(Note.Working,child,null);
            if(Str(fork,"model")!=Model || Str(fork,"reasoningEffort")!=Effort)
                throw new InvalidOperationException("GPT-6.3 Astra Medium ist nicht verfügbar.");
            var started=DateTime.UtcNow;
            var start=Call("turn/start",new {
                threadId=child,model=Model,effort=Effort,outputSchema=Output,
                input=new[]{new {type="text",text=note.Prompt(chat.Root)}}
            });
            turnId=Str(Map(start,"turn"),"id");
            if(String.IsNullOrEmpty(turnId))throw new InvalidDataException("Auftrags-ID fehlt.");
            var result=Result();
            string status=Str(result,"status"),summary=Str(result,"summary");
            if(String.IsNullOrWhiteSpace(summary))throw new InvalidDataException("Zusammenfassung fehlt.");
            if(status!="updated" && status!="unchanged")throw new InvalidOperationException(summary);
            if(status=="updated" && !Changed(chat.Root,Str(result,"file"),started))
                throw new InvalidDataException("Dateiänderung nicht bestätigt. "+summary);
            var label=status=="updated"?Note.Updated:Note.Unchanged;
            // Keep the result locally before destroying the only copy of the fork.
            save(label,child,summary);
            try {Delete(parent);}
            catch(Exception e) {
                save(label,child,summary+"\nFork behalten. "+e.Message);
                return;
            }
            save(label,null,summary);
        }
    }
}
