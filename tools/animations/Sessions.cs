using System;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

namespace Morgenhain {
    sealed partial class Studio {
        enum Group { Active, Queued, Done, Other, Edited, All }
        bool sessionsOpen, rebuildingSessions;
        Group sessionFilter=Group.All;
        Note session;
        static readonly string[] filters={"ActiveSessions","QueuedSessions","DoneSessions","OtherSessions","EditedSessions","AllSessions"};
        static readonly Brush[] colors={BrushFor("#79D7FF"),Gold,AccentText,BrushFor("#FFA495"),AccentText,Brushes.White};

        static Group Category(Note n) {
            if(n.Status==Note.Working)return Group.Active;
            if(n.Status==Note.Queued)return Group.Queued;
            if(n.Status==Note.Updated||n.Status==Note.Unchanged)return Group.Done;
            return Group.Other;
        }
        static string StatusLabel(Note n) {
            if(n.Status==Note.Working)return "Aktiv";
            if(n.Status=="In Codex eingereiht")return "Ohne Rückmeldung";
            return n.Status??"Status unklar";
        }
        static string LocalTime(string stamp) {
            DateTime date;
            return DateTime.TryParse(stamp,out date)?date.ToLocalTime().ToString("dd.MM. HH:mm"):"";
        }
        void SetupSessions() {
            Btn("Sessions").Click+=(s,e)=>ToggleSessions();
            Btn("SessionComment").Click+=(s,e)=>ToggleSessions();
            Btn("SessionJump").Click+=(s,e)=>{if(session!=null)OpenNote(SessionTarget(session));};
            UI<TextBox>("SessionSearch").TextChanged+=(s,e)=>RefreshSessions(true);
            UI<ListBox>("SessionList").SelectionChanged+=(s,e)=>{
                var row=UI<ListBox>("SessionList").SelectedItem as ListBoxItem;
                if(!rebuildingSessions && row!=null)ShowSession((Note)row.Tag);
            };
            foreach(Group group in Enum.GetValues(typeof(Group))) {
                var choice=group;
                Btn(filters[(int)choice]).Click+=(s,e)=>{
                    sessionFilter=choice;
                    if(choice==Group.All)UI<TextBox>("SessionSearch").Clear();
                    RefreshSessions(true);
                };
            }
            RefreshSessions();
        }
        internal void ReopenSessions() {
            if(!sessionsOpen)ToggleSessions();
            if(View.WindowState==WindowState.Minimized)View.WindowState=WindowState.Normal;
            View.Activate();
        }
        void ToggleSessions() {
            sessionsOpen=!sessionsOpen;
            UI<ColumnDefinition>("SideWidth").Width=new GridLength(sessionsOpen?292:235);
            UI<Border>("LibraryPane").Visibility=UI<Border>("CommentsPane").Visibility=Show(!sessionsOpen);
            UI<Border>("SessionsPane").Visibility=UI<Border>("SessionPane").Visibility=Show(sessionsOpen);
            if(sessionsOpen) {
                sessionFilter=Group.All;
                session=null;
                UI<Border>("Notice").Visibility=Visibility.Collapsed;
                UI<TextBox>("SessionSearch").Clear();
            } else {
                Text("NoPreview").Visibility=Visibility.Collapsed;
                UI<Grid>("PlayerPane").Visibility=Visibility.Visible;
            }
            RefreshSessions(true);
        }
        void RefreshSessions(bool choose=false) {
            var notes=book.Notes;
            var counts=new[]{notes.Count(n=>Category(n)==Group.Active),notes.Count(n=>Category(n)==Group.Queued),
                notes.Count(n=>Category(n)==Group.Done),notes.Count(n=>Category(n)==Group.Other),
                notes.Count(n=>n.Status==Note.Updated),notes.Count};
            string summary=counts[0]+" aktiv · "+(counts[1]>0?counts[1]+" warten · ":"")+counts[2]+" fertig";
            Btn("Sessions").Content=sessionsOpen?"← Bibliothek":"Sitzungen · "+summary;
            Btn("Sessions").ToolTip=sessionsOpen?"Zur Bibliothek · Esc":"Codex-Sitzungen · Strg+J\n"+summary;
            Text("PlayerHint").Text=sessionsOpen?"Klick oder Leertaste   Start / Pause      ← →   Einzelbild":
                "Leertaste   Start / Pause      ← →   Einzelbild      Klick ins Bild   Stelle markieren";
            surface.Cursor=sessionsOpen?System.Windows.Input.Cursors.Hand:System.Windows.Input.Cursors.Cross;
            if(!sessionsOpen)return;
            var labels=new[]{"Aktiv","Warten","Fertig",chat.Thread==null?"Lokal":"Prüfen","Geändert","Alle"};
            for(int i=0;i<filters.Length;i++) {
                var button=Btn(filters[i]);
                button.Content=labels[i]+"   "+counts[i];
                button.Background=i==(int)sessionFilter?Accent:Plain;
                button.Foreground=colors[i];
            }
            var term=Normal(UI<TextBox>("SessionSearch").Text.Trim());
            Text("SessionHint").Visibility=Show(term.Length==0);
            var matches=notes.Where(n=>(sessionFilter==Group.All||Category(n)==sessionFilter||
                (sessionFilter==Group.Edited&&n.Status==Note.Updated)) &&
                (term.Length==0||Normal(String.Join(" ",n.Name,n.Clip,n.Next,n.Message,n.Id,n.SessionId,n.Fork,n.Context,n.Detail,
                    n.Changes==null?"":String.Join(" ",n.Changes.Files.Concat(n.Changes.Clips.Select(c=>c.Clip))))).Contains(term)))
                .OrderBy(Category).ThenBy(n=>n.Status==Note.Queued?n.Created:null)
                .ThenByDescending(n=>n.Finished??n.Created).ToList();
            var list=UI<ListBox>("SessionList");
            rebuildingSessions=true;
            try {
                list.Items.Clear();
                foreach(var n in matches)list.Items.Add(SessionRow(n));
                list.SelectedIndex=matches.IndexOf(session);
                Text("NoSessions").Text=notes.Count==0?"Noch keine Aufträge.":"Keine passenden Sitzungen.";
                Text("NoSessions").Visibility=Show(matches.Count==0);
            } finally {rebuildingSessions=false;}
            // A finishing job must not switch the preview to a different character.
            if(choose && list.SelectedIndex<0) {
                if(matches.Count>0)list.SelectedIndex=0;
                else ShowSession(null);
            } else SessionDetails();
            if(choose && list.SelectedItem!=null)list.ScrollIntoView(list.SelectedItem);
        }
        ListBoxItem SessionRow(Note n) {
            var row=new DockPanel{Margin=new Thickness(1,4,3,4)};
            var top=new DockPanel{Margin=new Thickness(0,0,0,4)};
            DockPanel.SetDock(top,Dock.Top);
            top.Children.Add(new TextBlock{Text="●  "+StatusLabel(n),Foreground=colors[(int)Category(n)],FontSize=12,FontWeight=FontWeights.SemiBold});
            top.Children.Add(new TextBlock{Text=LocalTime(n.Finished??n.Created),FontSize=11,Foreground=Subtle,HorizontalAlignment=HorizontalAlignment.Right});
            row.Children.Add(top);
            if(n.Figure!=null && thumbs.ContainsKey(n.Figure))row.Children.Add(Thumbnail(thumbs[n.Figure],42));
            var lines=new StackPanel{Margin=new Thickness(6,0,0,0)};
            string clipName=n.Next!=null && n.Position>=n.Cut?n.Next:n.Clip;
            lines.Children.Add(new TextBlock{Text=n.Name+" · Stufe "+SessionTarget(n).Level,FontWeight=FontWeights.SemiBold,
                FontSize=13,Foreground=Brushes.White,TextTrimming=TextTrimming.CharacterEllipsis});
            lines.Children.Add(new TextBlock{Text=clipName,FontSize=12,Foreground=Subtle,TextTrimming=TextTrimming.CharacterEllipsis});
            lines.Children.Add(new TextBlock{Text=(n.Message??"").Replace('\n',' ').Replace('\r',' '),
                FontSize=12,Foreground=Brushes.White,TextTrimming=TextTrimming.CharacterEllipsis});
            row.Children.Add(lines);
            return new ListBoxItem{Tag=n,Content=row,ToolTip=n.Context+"\n"+n.Message};
        }
        Note SessionTarget(Note n) {
            if(n!=null && n.Level>=1 && n.Level<=3) {
                var actor=catalog.All.FirstOrDefault(f=>f.Id==n.Figure&&f.RepairStages);
                if(actor!=null && !n.Context.Split('\n')[0].Contains(actor.RankName(n.Level)))return n.AtFormerRank();
            }
            return n;
        }
        void ShowSession(Note n) {
            session=n;
            var target=SessionTarget(n);
            if(target!=null && Available(target))OpenNote(target);
            var job=running.FirstOrDefault(j=>j.Note==n);
            if(job!=null)Pick("ForkPicker").SelectedIndex=running.IndexOf(job);
            SessionDetails();
            UI<ScrollViewer>("SessionScroll").ScrollToHome();
        }
        void SessionDetails() {
            var n=session;
            var target=SessionTarget(n);
            bool missing=n!=null&&!Available(target);
            if(n!=null && !missing && Text("NoPreview").Visibility==Visibility.Visible)OpenNote(target);
            Text("NoPreview").Visibility=Show(missing);
            UI<Grid>("PlayerPane").Visibility=Show(!missing);
            UI<DockPanel>("SessionDetail").Visibility=Show(n!=null);
            Text("SessionPrompt").Visibility=Show(n==null);
            if(n==null)return;
            Btn("SessionJump").IsEnabled=!missing;
            Text("SessionStatus").Text=StatusLabel(n);
            Text("SessionStatus").Foreground=colors[(int)Category(n)];
            Text("SessionTime").Text="Auftrag vom "+LocalTime(n.Created)+(n.Finished==null?"":" · Ende "+LocalTime(n.Finished));
            var id=n.Fork??n.SessionId??n.Id;
            Text("SessionId").Text=(n.Fork!=null?"Fork":n.SessionId!=null?"Sitzung":"Auftrag")+" · "+id.Substring(0,Math.Min(8,id.Length));
            Text("SessionId").ToolTip=id;
            Text("SessionTarget").Text=n.Context+(n==target?"":"\nOriginal heute auf Stufe "+target.Level);
            Text("SessionMessage").Text=n.Message;
            SessionChanges(n);
            var job=running.FirstOrDefault(j=>j.Note==n);
            if(n.Status==Note.Working && job!=null)SessionProgress(job,true);
            else {
                Text("SessionResultTitle").Text=n.Status==Note.Queued?"Warteschlange":Category(n)==Group.Done?"Ergebnis":"Hinweis";
                Text("SessionResult").Text=n.Status==Note.Queued?
                    (running.Any(j=>j.Note.Figure==n.Figure)?"Ein Auftrag für diese Figur läuft noch.":"Wartet auf eine freie Sitzung.") :
                    n.Status=="In Codex eingereiht"?"Für diesen älteren Auftrag ist kein Ergebnis gespeichert.":n.Detail??StatusLabel(n);
                SessionLog(n);
            }
        }
        void SessionChanges(Note n) {
            var panel=UI<StackPanel>("SessionChanges");
            panel.Children.Clear();
            if(n.Status!=Note.Updated)return;
            var report=n.Changes;
            if(report==null) {
                panel.Children.Add(new TextBlock{Text="Bei diesem älteren Auftrag wurde keine Dateiliste gespeichert.",
                    Foreground=Subtle,FontSize=12,TextWrapping=TextWrapping.Wrap});
                return;
            }
            var actor=catalog.All.FirstOrDefault(f=>f.Id==n.Figure);
            if(report.Clips.Count>0)panel.Children.Add(new TextBlock{Text="Geänderte Animationen · "+report.Clips.Count,
                Foreground=AccentText,FontWeight=FontWeights.SemiBold,FontSize=13});
            foreach(var edit in report.Clips) {
                var target=new Note{Figure=n.Figure,Level=edit.Level,Direction=edit.Direction,Clip=edit.Clip,Position=edit.Frames[0]};
                bool enabled=Available(target);
                string angle=enabled?actor.Angles[edit.Direction]:"Nicht mehr verfügbar";
                string frames=String.Join(", ",edit.Frames.Select(i=>i+1));
                var jump=new Button{Content=new TextBlock{Text=edit.Clip+" · Stufe "+edit.Level+"\n"+angle+
                    (edit.Frames.Length==1?" · Bild ":" · Bilder ")+frames,TextWrapping=TextWrapping.Wrap,FontSize=12},
                    IsEnabled=enabled,Margin=new Thickness(0,5,0,0),HorizontalContentAlignment=HorizontalAlignment.Stretch,
                    ToolTip="Zum ersten geänderten Bild im aktuellen Projekt springen"};
                jump.Click+=(s,e)=>{
                    Text("NoPreview").Visibility=Visibility.Collapsed;
                    UI<Grid>("PlayerPane").Visibility=Visibility.Visible;
                    OpenNote(target);
                };
                panel.Children.Add(jump);
            }
            panel.Children.Add(new TextBlock{Text=report.Files.Length==0?"Bereits im Projekt vorhanden":"Dateien · "+report.Files.Length,
                Margin=new Thickness(0,10,0,5),Foreground=AccentText,FontSize=13,FontWeight=FontWeights.SemiBold});
            panel.Children.Add(new TextBlock{Text=String.Join("\n",report.Files),TextWrapping=TextWrapping.Wrap,Foreground=Subtle,FontSize=12});
        }
        void SessionProgress(Job job,bool keep) {
            Text("SessionResultTitle").Text="Live";
            Text("SessionResult").Text=job.Latest;
            if(keep)SessionLog(job.Note);
        }
        void SessionLog(Note n) {
            var log=n.Updates.AsEnumerable().Reverse();
            if(n.Status==Note.Working && n.Updates.Count>0 &&
               n.Updates.Last().EndsWith("   "+Text("SessionResult").Text,StringComparison.Ordinal))log=log.Skip(1);
            Text("UpdatesTitle").Text=log.Any()?"Verlauf · Neueste zuerst":"";
            Text("SessionUpdates").Text=String.Join("\n\n",log);
        }
    }
}
