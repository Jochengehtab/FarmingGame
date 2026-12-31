using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Web.Script.Serialization;
using Json = System.Collections.Generic.Dictionary<string,object>;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Threading;

namespace Morgenhain {
    static class Tests {
        static void Check(bool success,string text){if(!success)throw new Exception(text);}
        static void Click(Studio app,string id){app.UI<Button>(id).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));}
        static void Act(Studio app) {
            app.View.Dispatcher.Invoke(DispatcherPriority.Background,new Action(()=>{}));
            app.View.UpdateLayout();
        }
        static void AwaitChange(Studio app,Func<bool> ready,string label) {
            var end=DateTime.UtcNow.AddSeconds(12);
            while(!ready()&&DateTime.UtcNow<end) {
                Act(app);
                System.Threading.Thread.Sleep(20);
            }
            Check(ready(),label+" · "+app.UI<TextBlock>("Sync").ToolTip);
        }
        static void CheckSync(Catalog game,string tmp) {
            string root=Path.Combine(tmp,"watch");
            string assets=Directory.CreateDirectory(Path.Combine(root,"assets")).FullName;
            string atlas=Path.Combine(assets,"falter_sprites.png");
            string json=Path.Combine(assets,"falter_clips.json");
            var app=new Studio(new Catalog(root),new Chat(),new Notebook(Path.Combine(tmp,"offline")));
            var window=app.View;
            window.ShowInTaskbar=false;window.WindowStartupLocation=WindowStartupLocation.Manual;window.Left=-9000;window.ShowActivated=false;
            window.Show();Act(app);
            try {
                var list=app.UI<ListBox>("Library");
                var clips=app.UI<ComboBox>("Clip");
                var draft=app.UI<TextBox>("Draft");
                Check(list.Items.Count==0&&!app.UI<Button>("Send").IsEnabled,"empty launch");
                // Use existing game textures unchanged. All saves happen outside the game.
                File.Copy(game.PathFor("village_axes"),atlas);
                File.WriteAllText(json,@"{""name"":""Falter"",""columns"":8,""clips"":[{""name"":""A"",""start"":0,""durations"":[100,100]},{""name"":""B"",""start"":2,""durations"":[100,100]}]}");
                AwaitChange(app,()=>list.Items.Count==1&&clips.Items.Count==2,"auto-discover figure");
                var original=File.ReadAllText(json);
                var reference=new Catalog(root);
                Directory.CreateDirectory(Path.GetDirectoryName(ArtCheck.PathFor(reference)));
                ArtCheck.Write(reference);
                var warning=app.UI<TextBlock>("ArtWarning");
                Check(ArtCheck.Check(reference,reference.All.Single())=="","approved atlas");
                // Point just one clip at another existing pair of drawings.
                // This simulates a partial replacement without drawing test art.
                File.WriteAllText(json,original.Replace("\"start\":0","\"start\":4"));
                AwaitChange(app,()=>warning.IsVisible&&warning.Text.Contains("Teiländerung bei A"),"partial change");
                Check(warning.Text.Contains("B prüfen"),"other clip named in warning");
                // Production constructs the studio before Application.Run.
                var previous=System.Threading.SynchronizationContext.Current;
                Studio startup;
                try {
                    System.Threading.SynchronizationContext.SetSynchronizationContext(null);
                    startup=new Studio(new Catalog(root),new Chat(),new Notebook(Path.Combine(tmp,"startup")));
                } finally {System.Threading.SynchronizationContext.SetSynchronizationContext(previous);}
                startup.View.ShowInTaskbar=false;startup.View.WindowStartupLocation=WindowStartupLocation.Manual;
                startup.View.Left=-9000;startup.View.ShowActivated=false;
                startup.View.Show();
                try {
                    AwaitChange(startup,()=>startup.UI<TextBlock>("ArtWarning").Text.Contains("Teiländerung bei A"),"cold startup warning");
                } finally {startup.View.Close();}
                File.WriteAllText(json,original);
                AwaitChange(app,()=>!warning.IsVisible&&app.Capture("").Context.Contains("0,0 (48×96)"),"reference restored");
                app.UI<ComboBox>("Next").SelectedIndex=2;
                Click(app,"Cut");Click(app,"Forward");Click(app,"Forward");
                Check(app.Capture("").Context.Contains("144,0 (48×96)"),"inferred dimensions");
                File.WriteAllText(json,"{");
                AwaitChange(app,()=>app.UI<TextBlock>("Sync").ToolTip!=null,"incomplete save");
                Check(app.Capture("").Position==3,"last valid preview");
                File.Copy(game.PathFor("village_builders"),atlas,true);
                File.WriteAllText(json+".tmp",@"{""name"":""Falter"",""columns"":8,""clips"":[{""name"":""A"",""start"":0,""durations"":[200,100,100]},{""name"":""B"",""start"":3,""durations"":[80,90]},{""name"":""Neu"",""start"":5,""durations"":[70]}]}");
                File.Replace(json+".tmp",json,null);
                AwaitChange(app,()=>clips.Items.Count==3,"new clip");
                Check(app.Capture("").Position==4&&app.Capture("").Context.Contains("192,0 (48×288)"),"follow-up clip and new size");
                File.Copy(game.PathFor("village_axes"),atlas,true);
                AwaitChange(app,()=>app.Capture("").Context.Contains("192,0 (48×96)"),"PNG-only reload");
                draft.Text="Ansehen";Click(app,"Send");
                draft.Text="Entwurf am Falter";
                string export=Directory.CreateDirectory(Path.Combine(root,"art/pixelart/exports/sonne/flug-X")).FullName;
                File.Copy(game.PathFor("village_axes"),Path.Combine(export,"sheet.png"));
                File.WriteAllText(Path.Combine(export,"sheet.json"),@"{""project"":""sonne"",""animation"":""flug"",""sheet"":""sheet.png"",""columns"":8,""frames"":[{""x"":48,""y"":0,""w"":48,""h"":48,""ms"":137}]}");
                AwaitChange(app,()=>list.Items.Count==2,"new MCP export");
                File.Delete(atlas);
                AwaitChange(app,()=>list.Items.Count==1&&app.Capture("").Figure=="sonne","deleted figure fallback");
                Check(draft.Text=="Entwurf am Falter"&&!app.UI<Button>("Send").IsEnabled,"deleted target stays pinned");
                Check(app.Capture("").Context.Contains("art/pixelart/exports/sonne/flug-X/sheet.png")&&app.Capture("").Clip=="Flug","MCP path");
                Click(app,"Sessions");Act(app);
                Check(app.UI<TextBlock>("NoPreview").IsVisible&&!app.UI<Button>("SessionJump").IsEnabled&&
                    app.UI<TextBlock>("SessionMessage").Text=="Ansehen","missing preview keeps session and comment");
                Click(app,"SessionComment");
                draft.Clear();
                File.Delete(Path.Combine(export,"sheet.json"));
                AwaitChange(app,()=>list.Items.Count==0,"last figure deleted");
                Click(app,"Forward");Click(app,"Refresh");
                Check(!app.UI<Button>("Play").IsEnabled,"safe empty catalog");
                File.Copy(game.PathFor("village_axes"),atlas);
                AwaitChange(app,()=>list.Items.Count==1&&app.Capture("").Figure=="falter","return from empty");
                Console.WriteLine("OK automatic file discovery, metadata, atlas resizing, partial writes, deletion and recovery");
            } finally {app.UI<TextBox>("Draft").Clear();window.Close();}
        }
        static void CheckCompany(Catalog game,string tmp) {
            string root=Directory.CreateDirectory(Path.Combine(tmp,"company")).FullName;
            string assets=Directory.CreateDirectory(Path.Combine(root,"assets")).FullName;
            string art=Directory.CreateDirectory(Path.Combine(root,"art/pixelart/companies")).FullName;
            string roster=Path.Combine(Directory.CreateDirectory(Path.Combine(root,"src/game/model")).FullName,"village_roster.h");
            string header="enum class TroopLook {Standard,Brummfels,Alba,Falke,}; static constexpr int companySize=2; ";
            File.WriteAllText(roster,header+"static constexpr Company marshal{{ L::Standard, L::Alba, L::Falke, }};");
            string draw=Path.Combine(Directory.CreateDirectory(Path.Combine(root,"src/game/view")).FullName,"strategy_atlas.cpp");
            File.WriteAllText(draw,"drawCell(renderer,sheet,slot*8+clip*4+frame,8,48,48,{24,42},foot);");
            string spec=@"{""width"":48,""height"":48,""animations"":{""base"":{""durations"":[100]},""idle"":{""durations"":[80,90]},""tauchen"":{""durations"":[90,80,70,60,50,40]}}}";
            foreach(int l in new[]{1,3}) {
                File.Copy(game.PathFor("village_axes"),Path.Combine(assets,"company_void_"+l+".png"));
                foreach(string id in new[]{"d01","d02"})
                    File.WriteAllText(Path.Combine(art,"morgenhain-"+id+(l==1?"":"-3")+".json"),spec);
            }
            var group=new Catalog(root).All;
            Check(group.Count==2&&group[0].Ranks.SequenceEqual(new[]{1,3}),"variable roster and nonconsecutive ranks");
            var frames=group[1].Get(2,0)["Tauchen"];
            Check(frames.Length==6&&frames[5].Ms==40&&frames[0].Rect.Y==48,"custom movement and duration");
            File.WriteAllText(roster,header+"static constexpr Company marshal{{ L::Standard, L::Falke, }};");
            File.Copy(game.PathFor("village_builders"),Path.Combine(assets,"company_void_1.png"),true);
            var after=new Catalog(root).All.Single();
            Check(after.Id=="Falke"&&after.Get(1,0)["Tauchen"][0].Rect.Y==144,"resized atlas with remaining slot intact");
            File.Delete(Path.Combine(art,"morgenhain-d02.json"));
            Check(new Catalog(root).All.Single().Ranks.SequenceEqual(new[]{3}),"deleted rank");
            string characters=Directory.CreateDirectory(Path.Combine(assets,"characters")).FullName;
            File.Copy(game.PathFor("village_axes"),Path.Combine(characters,"fuchs.png"));
            File.WriteAllText(Path.Combine(root,"art/pixelart/fuchs.json"),spec);
            var guest=new Catalog(root).All.Single(f=>f.Id=="fuchs");
            Check(guest.Get(1,0)["Tauchen"][0].Rect.X==96,"discover matching project and packed PNG");
        }
        static byte[] RestPixels(Pictures pictures,Frame frame) {
            var image=pictures.Cell(frame);
            var ink=Pictures.Ink(image);
            var pixels=new byte[ink.Width*ink.Height*4];
            image.CopyPixels(ink,pixels,ink.Width*4,0);
            return BitConverter.GetBytes(ink.X-frame.X).Concat(BitConverter.GetBytes(ink.Y-frame.Y))
                .Concat(BitConverter.GetBytes(ink.Width)).Concat(pixels).ToArray();
        }
        static void CheckReview(Studio ui,Catalog c,Notebook book) {
            var filter=ui.UI<ComboBox>("Filter");
            var list=ui.UI<ListBox>("Library");
            var level=ui.UI<ComboBox>("Level");
            var angle=ui.UI<ComboBox>("Angle");
            var compare=ui.UI<CheckBox>("Compare");
            var reference=ui.UI<Image>("ReferenceSprite");
            var clip=ui.UI<ComboBox>("Clip");
            filter.SelectedIndex=2;
            Check(list.Items.Count==55&&level.Items.Count==6,"six-stage roster");
            clip.SelectedItem="Laufen";
            ui.UI<Slider>("Seek").Value=3;
            angle.SelectedIndex=6;
            compare.IsChecked=true;
            Act(ui);
            var expected=new Pictures(c).Cell(c.All.First(f=>f.Id=="hero").Get(4,6)["Laufen"][3]);
            var actual=(BitmapSource)reference.Source;
            var a=new byte[expected.PixelWidth*expected.PixelHeight*4];var b=new byte[a.Length];
            expected.CopyPixels(a,expected.PixelWidth*4,0);actual.CopyPixels(b,actual.PixelWidth*4,0);
            Check(a.SequenceEqual(b),"mirrored reference at matching frame");
            Screen(ui.View,"vergleich.png");
            Click(ui,"Plus");
            var zoom=ui.UI<Button>("Fit").Content;
            for(int i=1;i<=6;i++) {
                level.SelectedIndex=i-1;Act(ui);
                var note=ui.Capture("Test");
                Check(note.Level==i&&note.Direction==6&&note.Position==3&&note.Clip=="Laufen"&&
                    note.Context.Contains("roster_flower_"+i+".png"),"active review target "+i);
                Check((string)ui.UI<Button>("Play").Content=="Start"&&zoom.Equals(ui.UI<Button>("Fit").Content),"paused zoom");
                Check(reference.IsVisible==(i!=4)&&(reference.Source!=null)==(i!=4),"reference visibility");
            }
            ui.UI<ComboBox>("Next").SelectedItem="Laufen";
            Click(ui,"Cut");Click(ui,"Forward");Click(ui,"Forward");
            level.SelectedIndex=1;
            var follow=ui.Capture("Test");
            Check(follow.Position==follow.Cut+1&&follow.Level==2&&follow.Next=="Laufen","follow frame");
            var search=ui.UI<TextBox>("Search");
            search.Text="Leerenpriester";
            clip.SelectedItem="Angriff 3 · Vorstoß · Strahl";
            ui.UI<Slider>("Seek").Value=4;
            Check(ui.Capture("Test").Context.Contains("roster_void_rush_1.png · Ausschnitt 208,52"),"aimed attack source");
            clip.SelectedItem="Laufen";
            ui.UI<Slider>("Seek").Value=3;
            var old=ui.Capture("Test");
            old.Context="Leerenpriester · Stufe 1 · Rechts\nLaufen · Bild 4/8";
            book.Notes.Add(old);
            Click(ui,"Refresh");
            var jump=ui.UI<StackPanel>("History").Children.OfType<Button>().Last();
            jump.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            Check(ui.Capture("Test").Level==4&&ui.Capture("Test").Position==3&&old.Level==1,"original three-rank history");
            old.Status=Note.Updated;
            Click(ui,"Sessions");Act(ui);
            Check(ui.Capture("").Level==4&&old.Level==1&&ui.UI<TextBlock>("SessionTarget").Text.Contains("heute auf Stufe 4"),
                "old sessions use intact ranks without modifying their notes");
            Click(ui,"SessionComment");
            book.Notes.Remove(old);
            var change=ui.Capture("Test");
            change.Status=Note.Updated;
            change.Changes=new ChangeReport{Files=new[]{"Geändert · assets/sheet.png"}};
            var frame=c.All.First(f=>f.Id==change.Figure).Get(2,0)["Laufen"][1];
            change.Changes.cells[c.Relative(frame.Sheet)]=new HashSet<Int32Rect>{frame.Rect};
            change.Changes.Match(c,change.Figure);
            var saved=new JavaScriptSerializer();
            book.Notes.Add(saved.Deserialize<Note>(saved.Serialize(change)));
            Click(ui,"Sessions");Click(ui,"EditedSessions");Act(ui);
            var edits=ui.UI<StackPanel>("SessionChanges");
            Check(edits.Children.OfType<TextBlock>().Last().Text.Contains("assets/sheet.png"),"published file list");
            var clipJump=edits.Children.OfType<Button>().First();
            clipJump.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));Act(ui);
            Check(ui.Capture("").Level==2&&ui.Capture("").Position==1&&ui.Capture("").Clip=="Laufen","jump to changed frame");
            Screen(ui.View,"changed.png");
            Click(ui,"SessionJump");
            Check(ui.Capture("").Level==4&&ui.Capture("").Position==3,"back to original comment");
            ui.UI<TextBox>("SessionSearch").Text="sheet.png";
            Check(ui.UI<ListBox>("SessionList").Items.Count==1,"search in edited paths");
            Click(ui,"SessionComment");
            book.Notes.Clear();
            search.Text="---";
            Check(reference.Source==null,"empty comparison");
            compare.IsChecked=false;
            search.Clear();
        }
        static void CheckImages(Catalog c) {
            int clips=0,frames=0;
            string[] ranks={"hero","worker","blade","shield","spark","guard","archer","enemy_worker",
                "marshal","brummfels","bee","dragonfly","trade0","trade1","trade2"};
            foreach(var figure in c.All.Where(f=>f.CompanyMember || ranks.Contains(f.Id)))
                Check(figure.Ranks.SequenceEqual(Enumerable.Range(1,6)),figure.Id+" · Stufen 1 bis 6");
            var pictures=new Pictures(c);
            var positions=new Dictionary<string,HashSet<Int32Rect>>();
            foreach(var figure in c.All) for(int l=1;l<=figure.Levels;l++)for(int d=0;d<figure.Directions;d++){
                var takes=figure.Get(l,d);
                if(figure.Id=="hall"||figure.Id=="rival_hall") {
                    var wind=takes["Fahne · Windwechsel"];
                    for(int i=0;i<8;i++) {
                        var roof=takes["Normal"][i];
                        var strip=wind[i];
                        int stride=strip.Rect.Width*4;
                        var expected=new byte[stride*strip.Rect.Height];
                        var actual=new byte[expected.Length];
                        pictures.Sheet(roof.Sheet).CopyPixels(new Int32Rect(roof.Rect.X,roof.Rect.Y,
                            strip.Rect.Width,strip.Rect.Height),expected,stride,0);
                        pictures.Sheet(strip.Sheet).CopyPixels(strip.Rect,actual,stride,0);
                        Check(expected.SequenceEqual(actual),figure.Id+" · Fahne passt zum Dach auf Stufe "+l+" · Bild "+i);
                    }
                }
                if(figure.Id=="dragonfly")
                    Check(takes.ContainsKey("Laser")==(l==4),"The original laser demonstration belongs to the repaired dragonfly");
                if(figure.Id=="shield"&&l<=4&&d==0) {
                    var floating=takes["Im Wasser"];
                    Check(floating.Length==12&&floating.All(f=>f.Sheet=="roster_shield_float_"+l&&f.Ms==160)
                        &&floating.Select(f=>f.Rect).Distinct().Count()==12,"Shield knight floating loop");
                    Check(takes["Schwimmen"].Length==6&&takes["Schwimmen"].All(f=>f.Sheet=="roster_swim_"+l),
                        "Swimming keeps its own frames");
                    var greeting=takes["Interaktion · Posen"];
                    Check(greeting.Length==22&&greeting.First().Rect==greeting.Last().Rect,"Greeting returns to rest");
                }
                if(d<5&&new[]{"worker","shield","spark","archer"}.Contains(figure.Id))
                    Check(RestPixels(pictures,takes["Grundpose"][0]).SequenceEqual(RestPixels(pictures,takes["Ruhe 1"][0])),
                        figure.Name+" · Grundpose und Ruhe 1 · "+figure.Angles[d]+" · Stufe "+l);
                Check(takes.Count>0&&takes.Keys.SequenceEqual(figure.Get(l,0).Keys),figure.Id+" · Stufe "+l);
                foreach(var pair in takes){
                    clips++;
                    Check(pair.Value.Length>0,figure.Name);
                    foreach(var f in pair.Value) {
                        Check(f.Ms>0,figure.Id);
                        if(!positions.ContainsKey(f.Sheet))positions[f.Sheet]=new HashSet<Int32Rect>();
                        positions[f.Sheet].Add(f.Rect); frames++;
                    }
                }
            }
            foreach(string path in Directory.EnumerateFiles(Path.Combine(c.Root,"assets"),"*.png")) {
                string sheet=Path.GetFileNameWithoutExtension(path);
                if(System.Text.RegularExpressions.Regex.IsMatch(sheet,@"^(company_.+|roster_.+|village_trade|village_wake)_[123]$")&&!sheet.Contains("_shade_"))
                    Check(positions.ContainsKey(sheet),sheet+" · fehlt in der Animationsansicht");
            }
            foreach(int rank in Enumerable.Range(1,6))foreach(string attack in new[]{"strike","sweep","rush"}) {
                string sheet="roster_void_"+attack+"_"+rank;
                Check(positions[sheet].Count==16,sheet+" · beide Ebenen");
            }
            int transparent=0;
            foreach(var pair in positions) {
                var img=pictures.Sheet(pair.Key);int empty=0;
                foreach(var r in pair.Value){
                    Check(r.X>=0&&r.Y>=0&&r.X+r.Width<=img.PixelWidth&&r.Y+r.Height<=img.PixelHeight,pair.Key+" "+r);
                    byte[] pixels=new byte[r.Width*r.Height*4];img.CopyPixels(r,pixels,r.Width*4,0);
                    bool visible=false;
                    for(int i=3;i<pixels.Length;i+=4)if(pixels[i]!=0){visible=true;break;}
                    if(!visible){empty++;transparent++;}
                }
                if(empty>0) Console.WriteLine("{0}: {1} transparent cells",pair.Key,empty);
                Check(empty==0||pair.Key=="roster_volley"||pair.Key.StartsWith("collapse_")||
                    pair.Key=="village_hall_impact"||pair.Key=="village_hut_smoke",pair.Key);
            }
            Console.WriteLine("{0} entries, {1} variants, {2} frames, {3} sheets, {4} transparent effect cells",c.All.Count,clips,frames,positions.Count,transparent);
        }
        static void Screen(Window w,string file) {
            var path=Environment.GetEnvironmentVariable("MORGENHAIN_STUDIO_TEST");
            if(path==null)return;
            var img=new RenderTargetBitmap((int)w.ActualWidth,(int)w.ActualHeight,96,96,PixelFormats.Pbgra32);
            img.Render(w);
            var enc=new PngBitmapEncoder();enc.Frames.Add(BitmapFrame.Create(img));
            using(var output=File.Create(Path.Combine(path,file)))enc.Save(output);
        }

        static int Simulate() {
            Console.InputEncoding=new UTF8Encoding(false);
            Console.OutputEncoding=new UTF8Encoding(false);
            var json=new JavaScriptSerializer();
            string line,parent=null,child=Guid.NewGuid().ToString(),turn=Guid.NewGuid().ToString(),workspace=null;
            string test=File.Exists("case.txt")?File.ReadAllText("case.txt"):"ok";
            Action<object> emit=msg=>Console.WriteLine(json.Serialize(msg));
            while((line=Console.ReadLine())!=null) {
                var packet=json.Deserialize<Json>(line);
                var method=(string)packet["method"];
                if(method=="initialized")continue;
                object id=packet["id"],result=new {};
                var p=(Json)packet["params"];
                if(method=="thread/read"&&parent==null) {
                    result=new {thread=new {id=File.ReadAllText("parent.txt"),cwd=Directory.GetCurrentDirectory()}};
                } else if(method=="thread/fork") {
                    parent=File.ReadAllText("parent.txt");
                    workspace=(string)p["cwd"];
                    Check(workspace!=Directory.GetCurrentDirectory()&&Directory.Exists(workspace),"private copy");
                    Check((string)p["threadId"]==parent && (bool)p["excludeTurns"] && (string)p["sandbox"]=="workspace-write","parent");
                    Check((string)p["model"]=="gpt-6.3-astra" && (string)((Json)p["config"])["model_reasoning_effort"]=="medium","fork model");
                    if(test=="parent")child=parent;
                    result=new {thread=new {id=child,forkedFromId=parent,cwd=test=="wrongFolder"?Directory.GetCurrentDirectory():workspace},model=p["model"],reasoningEffort=test=="effort"?"high":"medium"};
                    if(test!="parallel")File.AppendAllText("created.txt",child+"\n");
                } else if(method=="turn/start") {
                    Check((string)p["threadId"]==child && child!=parent,"new child");
                    Check((string)p["model"]=="gpt-6.3-astra"&&(string)p["effort"]=="medium"&&p.ContainsKey("outputSchema"),"turn model");
                    var item=(Json)((System.Collections.IList)p["input"])[0];
                    string job=((string)item["text"]).Split('\n').Last();
                    if(test!="parallel") {
                        File.WriteAllText("received.txt",(string)item["text"]);
                        File.WriteAllText("workspace.txt",workspace);
                    }
                    var update=new {type="agentMessage",id="a",phase="commentary",text="Ich prüfe die Schritte."};
                    if(test=="live") {
                        emit(new {method="turn/plan/updated",@params=new {threadId=child,turnId=turn,plan=new[]{
                            new {status="inProgress",step="Schritte prüfen"},new {status="pending",step="Später"}}}});
                    }
                    emit(new {id,result=new {turn=new {id=turn}}});
                    if(test=="parallel") {
                        emit(new {method="item/completed",@params=new {threadId=child,turnId=turn,
                            item=new {type="agentMessage",id="a",phase="commentary",text="Live "+job}}});
                        File.WriteAllText(job+".started",workspace);
                        var limit=DateTime.UtcNow.AddSeconds(35);
                        while(!File.Exists(job+".resume")&&DateTime.UtcNow<limit)System.Threading.Thread.Sleep(15);
                    }
                    emit(new {method="turn/completed",@params=new {threadId=parent,turn=new {id=turn,status="failed"}}});
                    emit(new {method="turn/completed",@params=new {threadId=child,turn=new {id="other",status="failed"}}});
                    if(test=="interrupt"){
                        emit(new {method="item/completed",@params=new {threadId=child,turnId=turn,item=new {type="agentMessage",id="info",delivery="async",text="Prüfung läuft."}}});
                        emit(new {method="turn/completed",@params=new {threadId=child,turn=new {id=turn,status="interrupted"}}});
                        continue;
                    }
                    if(test=="serverRequest"){
                        emit(new {method="item/commandExecution/requestApproval",id=47,@params=new {threadId=child}});
                        return 0;
                    }
                    if(test=="live") {
                        emit(new {method="item/mcpToolCall/progress",@params=new {threadId=parent,turnId=turn,itemId="x",message="Fremder Chat"}});
                        emit(new {method="item/completed",@params=new {threadId=child,turnId="other",item=update}});
                        emit(new {method="item/reasoning/textDelta",@params=new {threadId=child,turnId=turn,itemId="x",delta="Intern"}});
                        emit(new {method="item/started",@params=new {threadId=child,turnId=turn,item=new {type="mcpToolCall",server="pixelart",tool="preview",arguments="Intern"}}});
                        emit(new {method="item/mcpToolCall/progress",@params=new {threadId=child,turnId=turn,itemId="x",message="Vorschau bereit"}});
                        emit(new {method="item/started",@params=new {threadId=child,turnId=turn,item=new {type="agentMessage",id="a",phase="commentary"}}});
                        emit(new {method="item/agentMessage/delta",@params=new {threadId=child,turnId=turn,itemId="a",delta="Ich prüfe"}});
                        emit(new {method="item/agentMessage/delta",@params=new {threadId=parent,turnId=turn,itemId="a",delta="Fremder Chat"}});
                        var end=DateTime.UtcNow.AddSeconds(12);
                        while(!File.Exists("resume") && DateTime.UtcNow<end)System.Threading.Thread.Sleep(10);
                        emit(new {method="item/completed",@params=new {threadId=child,turnId=turn,item=update}});
                        emit(new {method="item/completed",@params=new {threadId=child,turnId=turn,item=new {type="agentMessage",id="b",phase="partial_answer",text="Die Schritte stimmen."}}});
                        emit(new {method="turn/plan/updated",@params=new {threadId=child,turnId=turn,plan=new[]{new {status="completed",step="Schritte prüfen"}}}});
                        emit(new {method="item/started",@params=new {threadId=child,turnId=turn,item=new {type="agentMessage",id="c",phase="final_answer"}}});
                        emit(new {method="item/agentMessage/delta",@params=new {threadId=child,turnId=turn,itemId="c",delta="Intern"}});
                    }
                    string path=Path.Combine("assets",child+".txt");
                    if(test!="missing"&&test!="unchanged")File.WriteAllText(Path.Combine(workspace,path),"updated");
                    string status=test=="blocked"||test=="unchanged"?test:"updated";
                    var msg=new {type="agentMessage",phase="final_answer",text=json.Serialize(new {status,summary="Änderung geprüft.",file=path})};
                    emit(new {method="item/completed",@params=new {threadId=child,turnId=turn,item=msg}});
                    emit(new {method="turn/completed",@params=new {threadId=child,turn=new {id=turn,status="completed",items=test=="live"?new object[]{update,msg}:new object[0]}}});
                    continue;
                } else if(method=="thread/read") {
                    Check((string)p["threadId"]==child,"only inspect fork");
                    result=new {thread=new {id=child,forkedFromId=test=="mismatch"?child:parent,status=new {type="idle"}}};
                } else if(method=="thread/turns/list") {
                    result=new {data=new[]{new {id=test=="later"?"unexpected":turn}}};
                } else if(method=="thread/delete") {
                    if(test!="parallel")File.AppendAllText("deletes.txt",(string)p["threadId"]+"\n");
                    Check((string)p["threadId"]==child && child!=parent,"only delete fork");
                    if(test=="cleanup"){emit(new {id,error=new {code=-1,message="locked"}});continue;}
                } else if(method!="initialize")return 2;
                emit(new {id,result});
            }
            return 0;
        }
        static void Finish(Studio ui,Notebook book) {
            var start=DateTime.UtcNow;
            while(ui.Busy && (DateTime.UtcNow-start).TotalSeconds<15) {
                Act(ui);System.Threading.Thread.Sleep(10);
            }
            Act(ui);
        }
        static void ConcurrentNotes(Studio ui,Notebook book,string tmp) {
            File.WriteAllText(Path.Combine(tmp,"case.txt"),"parallel");
            ui.UI<TextBox>("Search").Clear();
            ui.UI<ComboBox>("Filter").SelectedIndex=0;
            var picker=ui.UI<ComboBox>("ForkPicker");
            var actors=ui.UI<ListBox>("Library");
            Action<int,string> send=(i,name)=>{
                actors.SelectedIndex=i;
                ui.UI<TextBox>("Draft").Text=name;
                Click(ui,"Send");
            };
            Func<string,bool> started=name=>File.Exists(Path.Combine(tmp,name+".started"));
            Action<string> resume=name=>File.WriteAllText(Path.Combine(tmp,name+".resume"),"");
            string[] names={"first","again","second","third","last"};
            try {
                send(0,"first");send(0,"again");send(1,"second");send(2,"third");send(3,"last");
                AwaitChange(ui,()=>started("first")&&started("second")&&started("third")&&
                    book.Notes.Count(n=>n.Updates.Any(u=>u.Contains("Live ")))==3,"three overlapping requests");
                Check(!started("again")&&!started("last")&&picker.Items.Count==3,"capacity and same figure lock");
                Check(picker.IsVisible,"active fork selector");
                for(int i=0;i<3;i++) {
                    picker.SelectedIndex=i;
                    string msg=new[]{"first","second","third"}[i];
                    Check(ui.UI<TextBlock>("LiveText").Text.EndsWith("Live "+msg),"independent updates "+msg);
                }
                Act(ui);Screen(ui.View,"parallel.png");
                var sessions=ui.UI<ListBox>("SessionList");
                ui.UI<ComboBox>("Scope").SelectedIndex=1;
                ui.UI<TextBox>("Draft").Text="Noch nicht gesendet";
                string draftTarget=ui.Capture("").Context;
                ui.View.Close();Act(ui);
                Check(ui.View.WindowState==WindowState.Minimized,"closing a busy studio keeps the queue alive");
                ui.ReopenSessions();Act(ui);
                Check(ui.View.WindowState!=WindowState.Minimized,"reopen running studio");
                Check(sessions.IsVisible && sessions.Items.Count==book.Notes.Count,"all sessions across characters");
                Check(ui.UI<Button>("ActiveSessions").Content.ToString().EndsWith("3")&&
                    ui.UI<Button>("QueuedSessions").Content.ToString().EndsWith("2"),"live counts");
                Click(ui,"QueuedSessions");Act(ui);
                Check(sessions.Items.Count==2&&ui.UI<TextBlock>("SessionMessage").Text=="again"&&
                    ui.UI<TextBlock>("SessionResult").Text.Contains("Figur"),"queue order and lock reason");
                Click(ui,"ActiveSessions");Act(ui);
                Check(sessions.Items.Count==3,"only active forks");
                sessions.SelectedItem=sessions.Items.Cast<ListBoxItem>().Single(x=>((Note)x.Tag).Message=="third");Act(ui);
                Check(ui.UI<TextBlock>("SessionResult").Text=="Live third"&&picker.SelectedIndex==2,"inspect the selected stream");
                Click(ui,"AllSessions");Act(ui);Screen(ui.View,"sessions.png");
                resume("second");
                AwaitChange(ui,()=>started("last"),"skip busy figure");
                Check(!started("again")&&ui.UI<TextBlock>("LiveText").Text.EndsWith("Live third"),"preserve selected job");
                Check(((Note)((ListBoxItem)sessions.SelectedItem).Tag).Message=="third"&&
                    ui.UI<TextBlock>("SessionResult").Text=="Live third","other completions never hijack the preview");
                resume("first");
                AwaitChange(ui,()=>started("again"),"same figure released");
                var roots=names.Select(n=>File.ReadAllText(Path.Combine(tmp,n+".started"))).ToArray();
                Check(roots.Distinct().Count()==5&&Directory.GetFiles(Path.Combine(roots[1],"assets"),"*.txt").Length>=2,"separate copies include earlier edits");
                foreach(var name in names)resume(name);
                Finish(ui,book);
                Check(!ui.Busy&&!picker.IsVisible&&book.Notes.Take(5).All(n=>n.Status==Note.Updated&&n.Fork==null&&n.Updates.Single().EndsWith("Live "+n.Message)),"all jobs finished");
                Check(ui.UI<TextBlock>("SessionStatus").Text==Note.Updated&&ui.UI<TextBlock>("SessionMessage").Text=="third"
                    &&ui.UI<TextBlock>("SessionResult").Text=="Änderung geprüft.","active session turns into result");
                Click(ui,"OtherSessions");Act(ui);
                Check(sessions.Items.Count==1&&!ui.UI<Button>("SessionJump").IsEnabled,"unconfirmed sessions kept separate");
                string notice=ui.UI<TextBlock>("NoticeTitle").Text;
                Click(ui,"NoticeOpen");Act(ui);
                var opened=(Note)((ListBoxItem)sessions.SelectedItem).Tag;
                Check(notice==opened.Name+" · "+opened.Status&&opened.Message==ui.UI<TextBlock>("SessionMessage").Text&&
                    ui.Capture("").Figure==opened.Figure,"notification syncs preview, filter and session");
                Click(ui,"SessionComment");
                Check(ui.UI<TextBox>("Draft").Text=="Noch nicht gesendet"&&ui.UI<TextBlock>("Target").Text.Contains(draftTarget),
                    "switching sessions preserves the original draft target");
                ui.UI<TextBox>("Draft").Clear();
                Check(roots.All(p=>!Directory.Exists(p)),"success cleanup");
                Console.WriteLine("OK three concurrent jobs, bounded queue, per-figure order, independent progress and cleanup");
            } finally {foreach(var name in names)resume(name);}
        }

        // Assemble test pairs from existing exports, without generating artwork.
        static void FramePair(BitmapSource src,int left,int right,string path) {
            byte[] pixels=new byte[96*48*4];
            src.CopyPixels(new Int32Rect(48*left,0,48,48),pixels,96*4,0);
            src.CopyPixels(new Int32Rect(48*right,0,48,48),pixels,96*4,48*4);
            var enc=new PngBitmapEncoder();
            enc.Frames.Add(BitmapFrame.Create(BitmapSource.Create(96,48,96,96,PixelFormats.Bgra32,null,pixels,96*4)));
            using(var output=File.Create(path))enc.Save(output);
        }
        static void CheckMerge(Catalog game,string tmp) {
            var root=Path.Combine(tmp,"merge");
            var assets=Directory.CreateDirectory(Path.Combine(root,"assets")).FullName;
            string png=@"assets\pair.png",path=Path.Combine(root,png);
            var sheet=new Pictures(game).Sheet("village_builders");
            FramePair(sheet,0,1,path);
            Func<int,ForkWorkspace> copy=x=>new ForkWorkspace(root,new Dictionary<string,HashSet<Int32Rect>>{
                {png,new HashSet<Int32Rect>{new Int32Rect(x,0,48,48)}}});
            using(var a=copy(0))using(var b=copy(48))using(var c=copy(0)) {
                FramePair(sheet,3,1,Path.Combine(a.Root,png));
                FramePair(sheet,0,5,Path.Combine(b.Root,png));
                FramePair(sheet,6,1,Path.Combine(c.Root,png));
                a.Publish(png,report=>Check(report.cells["assets/pair.png"].Single().X==0,"first edited cell"));
                b.Publish(png,report=>Check(report.cells["assets/pair.png"].Single().X==48,"independent merged cell"));
                FramePair(sheet,3,5,Path.Combine(assets,"expected.png"));
                var pics=new Pictures(new Catalog(root));
                byte[] expected=new byte[96*48*4],actual=new byte[expected.Length];
                pics.Sheet("expected").CopyPixels(expected,96*4,0);
                pics.Sheet("pair").CopyPixels(actual,96*4,0);
                Check(expected.SequenceEqual(actual),"lossless integration of exported cells");
                var before=File.ReadAllBytes(path);
                File.WriteAllText(Path.Combine(c.Root,"assets","extra.txt"),"other");
                try {c.Publish(png,report=>{});throw new Exception("same cell accepted");}catch(IOException){}
                Check(before.SequenceEqual(File.ReadAllBytes(path))&&!File.Exists(Path.Combine(assets,"extra.txt")),"atomic conflict");
            }
            string text=@"assets\data.txt";
            File.WriteAllText(Path.Combine(root,text),"first");
            using(var edit=copy(0)) {
                File.WriteAllText(Path.Combine(edit.Root,text),"second");
                try {edit.Publish(text,report=>{throw new InvalidDataException("catalog");});}catch(InvalidDataException){}
                Check(File.ReadAllText(Path.Combine(root,text))=="first","rollback failed preview");
                File.WriteAllText(Path.Combine(root,text),"external");
                try {edit.Publish(text,report=>{});throw new Exception("external change lost");}catch(IOException){}
                Check(File.ReadAllText(Path.Combine(root,text))=="external","protect external changes");
            }
            using(var edit=copy(0)) {
                string added=@"assets\new.txt";
                File.WriteAllText(Path.Combine(edit.Root,added),"new");
                File.Delete(Path.Combine(edit.Root,text));
                edit.Publish(added,report=>Check(report.Files.Length==2&&report.Files.Contains("Neu · assets/new.txt")&&
                    report.Files.Contains("Gelöscht · assets/data.txt"),"include unreported additions and deletions"));
            }
            Console.WriteLine("OK disjoint sheet cells, overlap conflict, external edits and rollback");
        }
        static void Scenarios(string tmp,Chat chat) {
            foreach(var test in new[]{"parent","effort","wrongFolder","interrupt","blocked","missing","mismatch","later","cleanup","unchanged","serverRequest","reloadError"}) {
                File.WriteAllText(Path.Combine(tmp,"case.txt"),test);
                var deletes=Path.Combine(tmp,"deletes.txt");int before=File.ReadAllLines(deletes).Length;
                string status=null,fork=null,progress=null;
                bool success=test=="unchanged"||test=="cleanup"||test=="later"||test=="mismatch";
                try {chat.Process(new Note{Thread=chat.Thread},(state,child,detail)=>{
                    if(test=="reloadError"&&state==Note.Updated)throw new InvalidDataException("catalog");
                    status=state;fork=child;
                },null,(text,keep)=>{if(keep)progress=text;});}
                catch(Exception){if(success)throw;status=Note.Failed;}
                Check(progress==(test=="interrupt"?"Prüfung läuft.":null),test+" public updates");
                Check(status==(success?(test=="unchanged"?Note.Unchanged:Note.Updated):Note.Failed),test+" status");
                Check(File.ReadAllLines(deletes).Length==before+(test=="cleanup"||test=="unchanged"?1:0),test+" delete");
                Check((fork==null)==(test=="parent"||test=="unchanged"),test+" preserved");
            }
        }

        [STAThread]
        public static int Main(string[] args) {
            if(args.Length==2&&args[1]=="--reference"){ArtCheck.Write(new Catalog(args[0]));return 0;}
            if(args.Length==2&&args[0]=="app-server"&&args[1]=="--stdio")return Simulate();
            string tmp=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString());
            Directory.CreateDirectory(tmp);
            try {
                const string effect="{\"animations\":{\"strike\":{\"effects\":[{\"id\":\"Licht\"}],\"durations\":[110,90,90,100,95,85,100,125]}}}";
                var ms=Catalog.CompanyTiming(effect,"test",new[]{"strike"})[0];
                Check(ms[0]==110&&ms[7]==125,"timing after effects");
                try {
                    Catalog.CompanyTiming(effect.Replace("125","0"),"test",new[]{"strike"});
                    throw new Exception("zero frame duration accepted");
                } catch(InvalidDataException) {}
                var c=new Catalog(args[0]);
                var application=new Application();
                System.Threading.SynchronizationContext.SetSynchronizationContext(new DispatcherSynchronizationContext(Dispatcher.CurrentDispatcher));
                string exe=Path.Combine(tmp,"codex.exe");
                File.Copy(typeof(Tests).Assembly.Location,exe);
                string id=Guid.NewGuid().ToString();
                var chat=Chat.Open(tmp,c.Root,new[]{"--bind",id,exe});
                var book=new Notebook(Path.Combine(tmp,"notes"));
                Check(Chat.Open(tmp,c.Root,new string[0]).Thread==id,"binding");
                File.WriteAllText(Path.Combine(tmp,"parent.txt"),id);
                chat.Root=tmp;
                chat.Scratch=Path.Combine(tmp,"forks");
                var ui=new Studio(c,chat,book);
                var w=ui.View;
                w.ShowInTaskbar=false;w.WindowStartupLocation=WindowStartupLocation.Manual;w.Left=-9000;w.ShowActivated=false;
                w.Show();Act(ui);Screen(w,"start.png");
                var list=ui.UI<ListBox>("Library");
                Check(list.Items.Count==c.All.Count,"library");
                CheckReview(ui,c,book);
                ui.UI<ComboBox>("Filter").SelectedIndex=1;
                Check(list.Items.Count==40,"companies");
                ui.UI<TextBox>("Search").Text="spulenhirsch";
                Check(list.Items.Count==1,"search");
                ui.UI<ComboBox>("Level").SelectedIndex=2;
                ui.UI<ComboBox>("Angle").SelectedIndex=1;
                ui.UI<ComboBox>("Next").SelectedIndex=2;
                Click(ui,"Cut");Click(ui,"Forward");Act(ui);
                var note=ui.Capture("Test");
                Check(note.Position==8&&note.Direction==1&&note.Level==3&&note.Name=="Spulenhirsch"&&note.Next=="Laufen","clip switch");
                Click(ui,"Refresh");
                Check(ui.Capture("Test").Context==note.Context,"asset reload");
                string message="Äpfel & Tee \"Zweig\" \\Test\\\nZweite Zeile & <alles> 💐\\";
                ui.UI<TextBox>("Draft").Text=message;
                File.WriteAllText(Path.Combine(tmp,"case.txt"),"live");
                var displayed=new List<string>();
                System.ComponentModel.DependencyPropertyDescriptor.FromProperty(TextBlock.TextProperty,typeof(TextBlock))
                    .AddValueChanged(ui.UI<TextBlock>("LiveText"),(s,e)=>displayed.Add(ui.UI<TextBlock>("LiveText").Text));
                Act(ui);Screen(w,"detail.png");Click(ui,"Forward");
                Click(ui,"Send");Click(ui,"Send");
                var stop=DateTime.UtcNow.AddSeconds(10);
                while(ui.Busy && !ui.UI<TextBlock>("LiveText").Text.Contains("Ich prüfe") && DateTime.UtcNow<stop) {
                    Act(ui);System.Threading.Thread.Sleep(10);
                }
                Act(ui);
                Check(ui.Busy&&ui.UI<Border>("Live").IsVisible&&ui.UI<TextBlock>("LiveTitle").Text.Contains("Spulenhirsch · Laufen"),"live while running");
                Check(ui.UI<TextBlock>("LiveText").Text.StartsWith("Ich prüfe")&&ui.UI<TextBlock>("LiveText").Text.Contains("Vorschau bereit"),"streamed commentary");
                Screen(w,"live.png");
                Click(ui,"Sessions");Act(ui);
                Check(ui.UI<TextBlock>("SessionResult").Text=="Ich prüfe"&&ui.UI<TextBlock>("SessionUpdates").Text.Contains("Vorschau bereit"),
                    "live draft and tool progress in the selected session");
                Click(ui,"SessionComment");
                File.WriteAllText(Path.Combine(tmp,"resume"),"");
                Finish(ui,book);
                File.Delete(Path.Combine(tmp,"case.txt"));
                Check(!ui.UI<Border>("Live").IsVisible&&displayed.Any(x=>x.Contains("pixelart · preview")),"live tool and cleanup");
                Check(!displayed.Any(x=>x.Contains("Intern")||x.Contains("Fremder Chat")||x.Contains("Später")||x.Contains("Änderung geprüft")),"public messages only");
                var updates=new Notebook(book.DirectoryPath).Notes.Single().Updates;
                Check(updates.Select(x=>x.Substring(11)).SequenceEqual(new[]{"Schritte prüfen","Vorschau bereit","Ich prüfe die Schritte.","Die Schritte stimmen.","Alle Planschritte abgeschlossen."}),"progress order, isolation, replay and storage");
                var details=ui.UI<StackPanel>("History").Children.OfType<Expander>().Single();
                details.IsExpanded=true;Act(ui);
                Check(((TextBlock)details.Content).Text.Contains("Die Schritte stimmen."),"expanded log");
                Screen(w,"progress.png");
                Check(book.Notes.Count==1&&book.Notes[0].Status==Note.Updated&&book.Notes[0].Fork==null,"fork "+book.Notes.First().Detail);
                Check(File.ReadAllText(Path.Combine(tmp,"received.txt"))==book.Notes.First().Prompt(File.ReadAllText(Path.Combine(tmp,"workspace.txt"))) && book.Notes.First().Context==note.Context && book.Notes.First().Message==message,"literal message");
                Check(new Notebook(book.DirectoryPath).Notes.Single().Message==message,"saved");
                Check(ui.UI<Border>("Notice").IsVisible&&ui.UI<TextBlock>("NoticeTitle").Text.Contains("Spulenhirsch"),"notice");
                Screen(w,"updated.png");
                Click(ui,"NoticeClose");Check(!ui.UI<Border>("Notice").IsVisible,"dismiss");
                ui.UI<TextBox>("Search").Clear();
                ui.UI<ComboBox>("Filter").SelectedIndex=0;
                list.SelectedIndex=0;Act(ui);
                ui.UI<CheckBox>("ShowAll").IsChecked=true;
                ui.UI<CheckBox>("ShowAll").RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                var card=(Button)ui.UI<StackPanel>("History").Children[0];
                card.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));Act(ui);
                Check(ui.Capture(message).Context==note.Context,"jump back");
                ui.UI<TextBox>("Draft").Text="Mein Entwurf";
                Click(ui,"Sessions");Act(ui);
                var selected=new Notebook(book.DirectoryPath).Notes.Single();
                Check(selected.Fork==null&&selected.SessionId!=null&&selected.Finished!=null,"keep session identity after cleanup");
                Check(selected.Changes.Files.Single()=="Neu · assets/"+selected.SessionId+".txt","persist actual file changes after fork cleanup");
                Check(ui.Capture("").Context==note.Context&&ui.UI<TextBlock>("SessionUpdates").Text.Contains("Die Schritte stimmen."),
                    "session opens exact follow-up clip, frame and public progress");
                Click(ui,"Prev");Click(ui,"SessionJump");Act(ui);
                Check(ui.Capture("").Context==note.Context,"jump to original frame");
                ui.UI<TextBox>("SessionSearch").Text="keine-treffer";Act(ui);
                Check(ui.UI<TextBlock>("NoSessions").IsVisible&&!ui.UI<DockPanel>("SessionDetail").IsVisible,"empty session filter");
                ui.UI<TextBox>("SessionSearch").Text=selected.SessionId.Substring(0,8);Act(ui);
                Check(ui.UI<ListBox>("SessionList").Items.Count==1&&ui.UI<TextBlock>("SessionResult").Text=="Änderung geprüft.","search by deleted session ID");
                Click(ui,"DoneSessions");Act(ui);Screen(w,"session-result.png");
                Click(ui,"Sessions");Act(ui);
                Check(ui.UI<TextBox>("Draft").Text=="Mein Entwurf" && list.IsVisible,"preserve draft when reviewing");
                ui.UI<TextBox>("Draft").Clear();
                w.Width=w.MinWidth;w.Height=w.MinHeight;Act(ui);Screen(w,"history.png");
                var failed=new Note{Id=Guid.NewGuid().ToString(),Thread=id,Context="Test",Created=DateTime.UtcNow.ToString("O"),Status="Versand läuft"};
                book.Store(failed);
                Check(new Notebook(book.DirectoryPath).Notes.Any(n=>n.Status=="Status unklar"),"retry safety");
                chat.Exe=Path.Combine(tmp,"missing.exe");
                ui.UI<TextBox>("Draft").Text="Fehlerfall";
                Click(ui,"Send");
                Finish(ui,book);
                Check(book.Notes[0].Status==Note.Failed,"failed send");
                chat.Exe=exe;
                var retry=(Button)ui.UI<StackPanel>("History").Children[1];
                retry.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                ui.UI<TextBox>("Draft").Text="Zweiter Auftrag";Click(ui,"Send");
                ui.UI<TextBox>("Draft").Text="Entwurf";
                Check(book.Notes[0].Status==Note.Queued,"queue during work");
                Finish(ui,book);
                Check(book.Notes[0].Status==Note.Updated&&book.Notes[1].Status==Note.Updated&&book.Notes.Count==4,"retry and queue");
                Check(book.Notes[0].Updates.Count==0&&book.Notes[1].Updates.Count==0,"no progress leakage");
                Check(ui.UI<TextBox>("Draft").Text=="Entwurf","draft preserved");ui.UI<TextBox>("Draft").Clear();
                var created=File.ReadAllLines(Path.Combine(tmp,"created.txt"));
                Check(created.Length==3&&created.Distinct().Count()==3&&!created.Contains(id)&&created.SequenceEqual(File.ReadAllLines(Path.Combine(tmp,"deletes.txt"))),"one child per request");
                Click(ui,"NoticeOpen");Act(ui);
                Check(ui.Capture("").Context==book.Notes[0].Context,"notice jump");
                CheckMerge(c,tmp);
                ConcurrentNotes(ui,book,tmp);
                CheckSync(c,tmp);
                CheckCompany(c,tmp);
                w.Close();
                Scenarios(tmp,chat);
                Console.WriteLine("OK UI, filtering, queue, fork isolation, notifications, cleanup, failure handling and history");
                CheckImages(c);
                return 0;
            }catch(Exception e){Console.Error.WriteLine(e);return 1;}
            finally {
                if(Path.GetDirectoryName(Path.GetFullPath(tmp))==Path.GetTempPath().TrimEnd(Path.DirectorySeparatorChar))
                    Directory.Delete(tmp,true);
            }
        }
    }
}
