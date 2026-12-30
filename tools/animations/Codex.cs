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
        readonly Action<string,bool> progress;
        readonly Dictionary<string,StringBuilder> drafts=new Dictionary<string,StringBuilder>();
        readonly HashSet<string> reported=new HashSet<string>();
        readonly Stopwatch previewClock=new Stopwatch();
        string previous;
        const int MaxText=3000;
        public Codex(Chat chat,Func<string,bool> confirm,Action<string,bool> progress) {
            this.confirm=confirm;
            this.progress=progress;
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
        Json Call(string method,object args,List<Json> early=null) {
            int id=++serial;
            Send(new {id,method,@params=args});
            var clock=Stopwatch.StartNew();
            while(true) {
                var response=Read(TimeSpan.FromMinutes(2)-clock.Elapsed);
                if(!response.ContainsKey("id")) {
                    if(early!=null && Str(Map(response,"params"),"threadId")==child)early.Add(response);
                    continue;
                }
                if(!Equals(response["id"],id))continue;
                var error=Map(response,"error");
                if(error!=null)throw new InvalidOperationException(method+" · "+Str(error,"message"));
                var result=Map(response,"result");
                if(result==null)throw new InvalidDataException("Fehlende Antwort auf "+method);
                return result;
            }
        }
        // Only public messages and explicit progress events enter the notebook.
        // No reasoning, command output, tool payloads or streamed final JSON.
        void Report(string text,bool keep=true) {
            if(progress==null||String.IsNullOrWhiteSpace(text))return;
            text=text.Trim();
            if(text.Length>MaxText)text=text.Substring(0,Char.IsHighSurrogate(text[MaxText-1])?MaxText-1:MaxText)+"…";
            if(keep) {
                if(text==previous)return;
                previous=text;
            }
            progress(text,keep);
        }
        static bool Commentary(Json item) {
            string phase=Str(item,"phase");
            return phase=="commentary"||phase=="partial_answer"||(phase==null&&Str(item,"delivery")=="async");
        }
        void Message(Json item) {
            if(Str(item,"type")!="agentMessage")return;
            string key=Str(item,"id"),text=Str(item,"text");
            if(Commentary(item)||(Str(item,"phase")==null&&key!=null&&drafts.ContainsKey(key))) {
                // turn/completed can replay items already delivered individually.
                if(key!=null && !reported.Add(key))return;
                StringBuilder draft;
                if(key!=null && drafts.TryGetValue(key,out draft)){
                    if(String.IsNullOrWhiteSpace(text))text=draft.ToString();
                    drafts.Remove(key);
                }
                Report(text);
            } else if(Str(item,"phase")==null||Str(item,"phase")=="final_answer")answer=text;
        }
        void Event(Json notification) {
            var p=Map(notification,"params");
            if(Str(p,"threadId")!=child)return;
            string method=Str(notification,"method");
            if(method=="turn/completed") {
                var turn=Map(p,"turn");
                if(Str(turn,"id")==turnId)finished=turn;
                return;
            }
            if(Str(p,"turnId")!=turnId)return;
            var item=Map(p,"item");
            string key=Str(p,"itemId");
            switch(method) {
                case "item/started":
                    if(Str(item,"type")=="agentMessage"&&Commentary(item)&&Str(item,"id")!=null) {
                        drafts[Str(item,"id")]=new StringBuilder();
                        previewClock.Reset();
                    } else if(Str(item,"type")=="mcpToolCall")
                        Report(Str(item,"server")+" · "+Str(item,"tool")+" …",false);
                    break;
                case "item/agentMessage/delta":
                    StringBuilder draft;
                    if(key!=null&&drafts.TryGetValue(key,out draft)&&draft.Length<MaxText) {
                        draft.Append(Str(p,"delta"));
                        if(!previewClock.IsRunning||previewClock.ElapsedMilliseconds>=125) {
                            Report(draft.ToString(),false);
                            previewClock.Restart();
                        }
                    }
                    break;
                case "item/completed":Message(item);break;
                case "item/mcpToolCall/progress":Report(Str(p,"message"));break;
                case "turn/plan/updated":
                    Report(Str(p,"explanation"));
                    object steps;
                    if(p.TryGetValue("plan",out steps)&&steps is System.Collections.IList) {
                        var plan=(System.Collections.IList)steps;
                        int done=0;
                        foreach(var step in plan) {
                            if(Str(step as Json,"status")=="completed")done++;
                            if(Str(step as Json,"status")=="inProgress")Report(Str(step as Json,"step"));
                        }
                        if(done>0&&done==plan.Count)Report("Alle Planschritte abgeschlossen.");
                    }
                    break;
            }
        }
        Json Result() {
            while(finished==null)Event(Read(TimeSpan.FromHours(1)));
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

        public void Run(Chat chat,Note note,Action<string,string,string> save,ForkWorkspace work) {
            string parent=Guid.Parse(chat.Thread).ToString();
            if(note.Thread!=parent)throw new InvalidOperationException("Kein passender Chat verbunden.");
            Call("initialize",new {clientInfo=new {name="morgenhain_studio",title="Morgenhain",version="2.0"}});
            Send(new {method="initialized"});
            // The bound chat can supply project-local tools such as pixelart.
            var source=Map(Call("thread/read",new {threadId=parent,includeTurns=false}),"thread");
            if(Str(source,"id")!=parent)throw new InvalidDataException("Der verbundene Hauptchat fehlt.");
            string cwd=work.Root;
            var config=new Json {{"model_reasoning_effort",Effort}};
            string mcp=Path.Combine(Str(source,"cwd")??"", "dist","src","server.js");
            if(Path.IsPathRooted(mcp)&&File.Exists(mcp)) {
                string store=Path.Combine(cwd,"art","pixelart");
                if(work.Company)store=Path.Combine(store,"companies");
                config["mcp_servers"]=new {pixelart=new {command="node",args=new[]{mcp,store},cwd,startup_timeout_sec=20,tool_timeout_sec=60}};
            }
            var fork=Call("thread/fork",new {
                threadId=parent,cwd,model=Model,excludeTurns=true,sandbox="workspace-write",config
            });
            var thread=Map(fork,"thread");
            child=Guid.Parse(Str(thread,"id")).ToString();
            if(!Matches(thread,parent))throw new InvalidDataException("Ungültiger Fork. Hauptchat bleibt unberührt.");
            save(Note.Working,child,null);
            if(!String.Equals(Str(thread,"cwd"),cwd,StringComparison.OrdinalIgnoreCase))
                throw new InvalidOperationException("Arbeitskopie wurde vom Fork nicht übernommen.");
            if(Str(fork,"model")!=Model || Str(fork,"reasoningEffort")!=Effort)
                throw new InvalidOperationException("GPT-6.3 Astra Medium ist nicht verfügbar.");
            // Some notifications arrive before the server confirms the turn ID.
            var early=new List<Json>();
            work.Keep=true;
            var start=Call("turn/start",new {
                threadId=child,model=Model,effort=Effort,outputSchema=Output,
                input=new[]{new {type="text",text=note.Prompt(cwd)}}
            },early);
            turnId=Str(Map(start,"turn"),"id");
            if(String.IsNullOrEmpty(turnId))throw new InvalidDataException("Auftrags-ID fehlt.");
            foreach(var notification in early)Event(notification);
            var result=Result();
            string status=Str(result,"status"),summary=Str(result,"summary");
            if(String.IsNullOrWhiteSpace(summary))throw new InvalidDataException("Zusammenfassung fehlt.");
            if(status!="updated" && status!="unchanged")throw new InvalidOperationException(summary);
            var label=status=="updated"?Note.Updated:Note.Unchanged;
            // Keep the result locally before destroying the only copy of the fork.
            if(status=="updated") {
                Report("Übernehme und prüfe die Änderungen …",false);
                work.Publish(Str(result,"file"),report=>{
                    note.Changes=report;
                    try {save(label,child,summary);}
                    catch {note.Changes=null;throw;}
                });
            } else {
                if(work.HasChanges())throw new InvalidDataException("Der Fork meldet keine Änderung, hat aber Dateien geändert.");
                save(label,child,summary);
            }
            try {Delete(parent);}
            catch(Exception e) {
                save(label,child,summary+"\nFork behalten. "+e.Message+"\nArbeitskopie · "+work.Root);
                return;
            }
            work.Keep=false;
            save(label,null,summary);
        }
    }
}
