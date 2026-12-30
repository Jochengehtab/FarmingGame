using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using System.Windows;

namespace Morgenhain {
    sealed partial class Catalog {
        public readonly string Stamp;
        readonly Dictionary<string,Int32Rect> sizes=new Dictionary<string,Int32Rect>();
        readonly Dictionary<string,Int32Rect> native=new Dictionary<string,Int32Rect>();
        readonly Dictionary<string,int[]> ranksByName=new Dictionary<string,int[]>();
        readonly JavaScriptSerializer json=new JavaScriptSerializer {MaxJsonLength=32*1024*1024};
        static readonly string[] sources={"src/game/model/village_roster.h","src/engine/view/roster_timing.h",
            "src/game/view/friendly_gestures.cpp","src/game/view/strategy_atlas.cpp","src/engine/view/shield_idle.h"};

        static IEnumerable<FileInfo> Files(string root,string folder,string pattern,bool recursive=true) {
            var dir=new DirectoryInfo(Path.Combine(root,folder));
            if(!dir.Exists)yield break;
            foreach(var file in dir.EnumerateFiles(pattern))yield return file;
            if(recursive)foreach(var sub in dir.EnumerateDirectories()) {
                if(sub.Name.StartsWith(".")||sub.Name=="frames"||(sub.Attributes&FileAttributes.ReparsePoint)!=0)continue;
                foreach(var file in Files(root,sub.FullName,pattern))yield return file;
            }
        }
        // Poll file metadata, never the contents of the PNGs. Also catches directory
        // swaps, editors writing via rename and changes made while the PC slept.
        public static string SourceStamp(string root) {
            var files=Files(root,"assets","*").Concat(Files(root,"art/pixelart","*.json"))
                .Concat(Files(root,"art/pixelart/exports","*.png"))
                .Where(f=>f.Extension.Equals(".png",StringComparison.OrdinalIgnoreCase)||f.Extension.Equals(".json",StringComparison.OrdinalIgnoreCase))
                .Concat(Files(root,"tools/animations","ArtReference.tsv",false))
                .Concat(sources.Select(s=>new FileInfo(Path.Combine(root,s))).Where(f=>f.Exists));
            var stamp=new StringBuilder();
            foreach(var f in files.OrderBy(f=>f.FullName,StringComparer.Ordinal))
                stamp.Append(f.FullName).Append('|').Append(f.Length).Append('|').Append(f.LastWriteTimeUtc.Ticks)
                    .Append('|').Append(f.CreationTimeUtc.Ticks).AppendLine();
            return stamp.ToString();
        }
        string ReadSource(string name) {
            string path=Path.Combine(Root,name);
            return File.Exists(path)?File.ReadAllText(path):"";
        }
        static string Title(string id) {
            var s=id.Replace('_',' ').Replace('-',' ').Trim();
            return s.Length==0?id:Char.ToUpperInvariant(s[0])+s.Substring(1);
        }
        int[] Levels(string stem) {
            int[] found;
            if(!ranksByName.TryGetValue(stem,out found)) {
                found=Files(Root,"assets",stem+"_*.png",false).Select(f=>Regex.Match(f.Name,@"_(\d+)\.png$"))
                    .Where(m=>m.Success&&m.Index==stem.Length).Select(m=>int.Parse(m.Groups[1].Value))
                    .Where(n=>n>0).Distinct().OrderBy(n=>n).ToArray();
                ranksByName.Add(stem,found);
            }
            return found;
        }
        bool Ranked(string key) {return Levels("roster_"+key).Length>0;}
        bool Exists(string sheet){return Size(sheet).Width>0;}
        static int Big(byte[] b,int i){return (b[i]<<24)|(b[i+1]<<16)|(b[i+2]<<8)|b[i+3];}
        Int32Rect Size(string sheet) {
            Int32Rect size;
            if(sizes.TryGetValue(sheet,out size))return size;
            string path=PathFor(sheet);
            if(File.Exists(path))using(var stream=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
            using(var reader=new BinaryReader(stream)) {
                var h=reader.ReadBytes(24);
                if(h.Length!=24||Big(h,0)!=unchecked((int)0x89504E47)||Big(h,12)!=0x49484452||Big(h,16)<=0||Big(h,20)<=0)
                    throw new InvalidDataException(sheet+" · PNG-Kopf unvollständig");
                stream.Seek(-8,SeekOrigin.End);
                if(Big(reader.ReadBytes(4),0)!=0x49454E44)throw new InvalidDataException(sheet+" · PNG noch nicht vollständig");
                size=new Int32Rect(0,0,Big(h,16),Big(h,20));
            }
            return sizes[sheet]=size;
        }

        // The legacy game packs several roles on a single canvas. Use its native
        // coordinate system for old cuts, then map both edges to the actual PNG.
        void Reference(string key,int width,int height) {native[key]=new Int32Rect(0,0,width,height);}
        void ReferenceLayouts() {
            foreach(var pair in sheets) {
                var rows=pair.Value;
                if(rows.Count==0)continue;
                Reference("roster_"+pair.Key,rows.Max(r=>r[1]*r[2]),
                    rows.Max(r=>r[0]+((lengths[r[6]].Length+r[1]-1)/r[1])*r[3]));
            }
            Reference("roster_flower",13*90,6*90); Reference("roster_camp",28*73,20*73+5*106);
            Reference("roster_swim",21*53,15*53); Reference("roster_friends",12*64,6*64);
            Reference("roster_petals",8*64,4*56); Reference("village_wake",6*104,6*80);
            Reference("village_motion",16*174,20*156); Reference("village_walls",7*64,3*84);
            Reference("village_posts",16*64,30*64); Reference("village_builder_hut",8*72,20*60);
            Reference("village_infirmary",8*80,20*68);
            Reference("village_boathouse",8*72,20*60);
            Reference("village_depot",16*81,20*68); Reference("village_wind",8*102,3*638);
            Reference("depot_lift",15*42,3*44);
            Reference("village_hall_impact",5*160,4*128);Reference("village_hut_smoke",8*32,4*32);
            Reference("village_axes",8*48,2*48); Reference("village_builders",8*48,6*48);
            Reference("village_trade",12*50,169); Reference("collapse",8*128,10*120);
            Reference("character_animation",4*32,11*32);Reference("scout_side_idle",4*32,32);
            Reference("scout_combat",6*48,2*40);Reference("mine_crossing",16*40,9*48);
            Reference("mine_cart",8*32,17*32);Reference("airship",3*72,3*48);
            Reference("story_beat",9*32,3*32);Reference("story_override",4*240,4*96);
            Reference("story_shaft",4*52,3*160);Reference("village_embers",6*112,6*88);
        }
        readonly Dictionary<string,Int32Rect> bases=new Dictionary<string,Int32Rect>();
        Frame Fit(Frame f) {
            Int32Rect origin;
            if(!bases.TryGetValue(f.Sheet,out origin)) {
                string key=f.Sheet.StartsWith("collapse_")?"collapse":Regex.Replace(f.Sheet,@"_\d+$","");
                if(!native.TryGetValue(key,out origin))origin=Size(f.Sheet);
                bases.Add(f.Sheet,origin);
            }
            var size=Size(f.Sheet);
            if(size==origin)return f;
            double sx=(double)size.Width/origin.Width,sy=(double)size.Height/origin.Height;
            var r=f.Rect;
            int x=(int)Math.Round(r.X*sx),y=(int)Math.Round(r.Y*sy);
            return new Frame(f.Sheet,x,y,(int)Math.Round((r.X+r.Width)*sx)-x,(int)Math.Round((r.Y+r.Height)*sy)-y,
                (int)Math.Round(f.X*sx),(int)Math.Round(f.Y*sy),f.Ms);
        }
        void Validate(Frame f) {
            var s=Size(f.Sheet);var r=f.Rect;
            if(r.Width<=0||r.Height<=0||r.X<0||r.Y<0||r.X>s.Width-r.Width||r.Y>s.Height-r.Height||f.Ms<=0)
                throw new InvalidDataException(f.Sheet+" · Ungültiger Bildausschnitt "+r+" in "+s+" oder Bilddauer "+f.Ms);
        }

        sealed class Imported {
            public string Id,Name,Group;
            public bool Company;
            public readonly SortedDictionary<int,Dictionary<string,Frame[]>> Ranks=new SortedDictionary<int,Dictionary<string,Frame[]>>();
        }
        readonly Dictionary<string,Imported> imports=new Dictionary<string,Imported>(StringComparer.OrdinalIgnoreCase);
        Dictionary<string,Frame[]> Import(string id,string name,string group,int rank,bool company=false) {
            Imported found;
            if(!imports.TryGetValue(id,out found))
                imports[id]=found=new Imported {Id=id,Name=name,Group=group,Company=company};
            if(!found.Ranks.ContainsKey(rank))found.Ranks[rank]=new Dictionary<string,Frame[]>();
            return found.Ranks[rank];
        }
        void PrepareFigures() {
            ReferenceLayouts();
            var legacy=All.ToList();All.Clear();
            foreach(var actor in legacy) {
                Imported extra;
                imports.TryGetValue(actor.Id,out extra);
                var byRank=new SortedDictionary<int,Dictionary<string,Frame[]>[]>();
                for(int l=1;l<=actor.Levels;l++) {
                    int rank=actor.Ranks[l-1];
                    var angles=new Dictionary<string,Frame[]>[actor.Directions==8?5:1];
                    for(int d=0;d<angles.Length;d++) {
                        var clips=angles[d]=new Dictionary<string,Frame[]>();
                        foreach(var p in actor.Get(l,d)) {
                            if(p.Value.Length==0||p.Value.Any(f=>!Exists(f.Sheet)))continue;
                            var frames=p.Value.Select(Fit).ToArray();
                            foreach(var f in frames)Validate(f);
                            clips.Add(p.Key,frames);
                        }
                        if(extra!=null&&extra.Ranks.ContainsKey(rank))
                            foreach(var p in extra.Ranks[rank])clips[p.Key]=p.Value;
                    }
                    if(angles.All(a=>a.Count>0))byRank.Add(rank,angles);
                }
                if(extra!=null) {
                    foreach(var p in extra.Ranks)if(!byRank.ContainsKey(p.Key)&&p.Value.Count>0)
                        byRank[p.Key]=Enumerable.Repeat(p.Value,actor.Directions==8?5:1).ToArray();
                    imports.Remove(actor.Id);
                }
                if(byRank.Count==0)continue;
                int[] levels=byRank.Keys.ToArray();
                All.Add(new Figure(actor.Id,actor.Name,actor.Group,levels.Length,actor.Directions,(l,d)=>byRank[levels[l-1]][d],levels));
            }
            foreach(var actor in imports.Values) {
                int[] levels=actor.Ranks.Where(p=>p.Value.Count>0).Select(p=>p.Key).ToArray();
                if(levels.Length==0)continue;
                All.Add(new Figure(actor.Id,actor.Name,actor.Group,levels.Length,2,(l,d)=>actor.Ranks[levels[l-1]],levels){CompanyMember=actor.Company});
            }
        }

        readonly Dictionary<string,string> projectIds=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        static readonly Dictionary<string,string> labels=new Dictionary<string,string>{
            {"idle","Ruhe"},{"walk","Laufen"},{"strike","Angriff 1 · Schlag"},{"sweep","Angriff 2 · Schwung"},
            {"rush","Angriff 3 · Vorstoß"},{"swim","Schwimmen"}
        };
        static string Label(string key) {return labels.ContainsKey(key)?labels[key]:Title(key);}
        // Effects may precede durations in a pixelart project. Ignore property order.
        static Project ProjectData(string text,string project) {
            var data=new JavaScriptSerializer {MaxJsonLength=32*1024*1024}.Deserialize<Project>(text);
            if(data==null||data.animations==null)throw new InvalidDataException(project);
            foreach(var pair in data.animations) {
                var clip=pair.Value;
                if(clip==null||clip.durations==null||clip.durations.Length==0||clip.durations.Any(t=>t<=0))
                    throw new InvalidDataException(project+" · "+pair.Key);
            }
            return data;
        }
        internal static int[][] CompanyTiming(string text,string project,string[] keys) {
            var data=ProjectData(text,project);
            return keys.Select(k=>data.animations[k].durations).ToArray();
        }
        void ReadCompanies() {
            string roster=ReadSource("src/game/model/village_roster.h");
            string drawing=ReadSource("src/game/view/strategy_atlas.cpp");
            var layout=Regex.Match(drawing,@"drawCell\(\s*renderer,\s*sheet,\s*slot\s*\*\s*(\d+)\s*\+\s*clip\s*\*\s*\d+\s*\+\s*frame,\s*(\d+),\s*(\d+),\s*(\d+),\s*\{(\d+),\s*(\d+)\}");
            var grid=layout.Success?layout.Groups.Cast<Group>().Skip(1).Select(m=>int.Parse(m.Value)).ToArray():new[]{48,24,52,52,26,39};
            var names=new[]{"Dunkler Marschall","Brummfels","Elektrobiene","Dampflibelle"};
            var leaders=new[]{"marshal","brummfels","bee","dragonfly"};
            var banks=new[]{"void","motor","volt","steam"};
            var defs=Regex.Matches(roster,@"static\s+constexpr\s+Company\s+(\w+)\s*\{\s*\{([\s\S]*?)\}\s*\}\s*;");
            var looks=Regex.Match(roster,@"enum class TroopLook\s*\{([^}]+)").Groups[1].Value.Split(',')
                .Select(s=>s.Trim()).Skip(2).Where(s=>s.Length>0).ToList();
            int capacity;
            int.TryParse(Regex.Match(roster,@"companySize\s*=\s*(\d+)").Groups[1].Value,out capacity);
            int next=0;
            foreach(Match def in defs) {
                int g=Array.IndexOf(new[]{"marshal","golem","bee","dragonfly"},def.Groups[1].Value);
                if(g<0)g=Array.IndexOf(banks,def.Groups[1].Value);
                string bank=g<0?def.Groups[1].Value:banks[g];
                string team=g<0?Title(bank):names[g];
                if(g==0)Person("marshal",team,team,8);
                if(g>0)Boss(leaders[g],team,team);
                var members=Regex.Matches(def.Groups[2].Value,@"L::(\w+)\s*,").Cast<Match>().Skip(1).Select(m=>m.Groups[1].Value).ToArray();
                var slots=new SortedDictionary<int,string>();
                foreach(string id in members) {
                    int slot=looks.IndexOf(id)-(capacity>0&&g>=0?g*capacity:next);
                    if(slot<0||slots.ContainsKey(slot)||slot>Math.Max(capacity,members.Length))slot=Array.IndexOf(members,id);
                    slots[slot]=id;
                }
                next+=members.Length;
                string prefix="company_"+bank;
                foreach(int l in Levels(prefix)) {
                    string sheet=prefix+"_"+l;
                    var size=Size(sheet);
                    int start=0,previous=-1;
                    foreach(var pair in slots) {
                        int slot=pair.Key;
                        start+=(slot-previous-1)*grid[0];previous=slot;
                        string id=pair.Value;
                        string project="morgenhain-"+(g<0?bank:"dmes"[g].ToString())+(slot+1).ToString("00")+(l==1?"":"-"+l);
                        projectIds[project]=id;
                        string path=Path.Combine(Root,"art/pixelart/companies",project+".json");
                        if(!File.Exists(path)){start+=grid[0];continue;}
                        var data=ProjectData(File.ReadAllText(path),project);
                        int w=data.width,h=data.height;
                        if(w<=0||h<=0)throw new InvalidDataException(project);
                        int rows=(Math.Max(capacity,slots.Keys.Max()+1)*grid[0]+grid[1]-1)/grid[1];
                        if(size.Width%w!=0||size.Height%h!=0||
                            (w==grid[2]&&h==grid[3]&&size.Width%grid[1]==0&&size.Height%rows==0&&capacity>0)) {
                            if(size.Width%grid[1]!=0||size.Height%rows!=0)throw new InvalidDataException(sheet+" · Raster");
                            w=size.Width/grid[1];h=size.Height/rows;
                        }
                        var clips=Import(id,id.Replace("ae","ä").Replace("oe","ö").Replace("ue","ü"),team,l,true);
                        int offset=0;
                        foreach(var p in data.animations.Where(p=>p.Key!="base")) {
                            int[] times=p.Value.durations;
                            var frames=Cells(sheet,size.Width/w,w,h,start+offset,times,w*grid[4]/grid[2],h*grid[5]/grid[3]);
                            clips[Label(p.Key)]=frames;
                            offset+=times.Length;
                        }
                        if(id=="Leerenpriester")PriestLayers(clips,l);
                        start+=offset;
                    }
                }
            }
        }

        // The game aims the eye and beam at a live target. Keep the two authored
        // rows separately addressable so a comment points at the exact source cell.
        void PriestLayers(Dictionary<string,Frame[]> clips,int rank) {
            foreach(string attack in new[]{"strike","sweep","rush"}) {
                string sheet="roster_void_"+attack+"_"+rank;
                string name=Label(attack);
                if(!Exists(sheet)||!clips.ContainsKey(name))continue;
                var size=Size(sheet);
                var times=clips[name].Select(f=>f.Ms).ToArray();
                int n=times.Length;
                if(size.Width%n!=0||size.Height%2!=0)throw new InvalidDataException(sheet+" · Raster");
                int w=size.Width/n,h=size.Height/2;
                clips[name+" · Körper"]=Cells(sheet,n,w,h,0,times,w/2,h*39/52);
                clips[name+(attack=="rush"?" · Strahl":" · Auge")]=Cells(sheet,n,w,h,n,times,w/2,attack=="rush"?h*39/52:h/2);
            }
        }

        Frame[] Cells(string sheet,int columns,int w,int h,int start,int[] durations,int px,int py) {
            if(w<=0||h<=0||columns<1||start<0||durations==null||durations.Length==0)throw new InvalidDataException(sheet);
            return durations.Select((ms,i)=>{
                int n=checked(start+i);
                var f=new Frame(sheet,checked(n%columns*w),checked(n/columns*h),w,h,px,py,ms);
                Validate(f);
                return f;
            }).ToArray();
        }

        // Native pixelart export (sheet.json) and the game's *_clips.json format.
        sealed class Cell {
            public int x {get;set;} public int y {get;set;} public int w {get;set;}
            public int h {get;set;} public int ms {get;set;}
        }
        sealed class Take {
            public string name {get;set;} public int start {get;set;}
            public int[] durations {get;set;}
        }
        sealed class Manifest {
            public string project {get;set;} public string animation {get;set;} public string sheet {get;set;}
            public string id {get;set;} public string name {get;set;} public string group {get;set;}
            public int level {get;set;} public string texture {get;set;}
            public int columns {get;set;} public int[] cell {get;set;} public int[] pivot {get;set;}
            public Take[] clips {get;set;} public Cell[] frames {get;set;}
            public Manifest laser {get;set;} public int[] durations {get;set;}
            public Dictionary<string,Animation> animations {get;set;}
            public int width {get;set;} public int height {get;set;}
        }
        void ProjectClips(Manifest m,string sheet,Dictionary<string,Frame[]> clips) {
            var size=Size(sheet);
            if(m.width<1||m.height<1||size.Width%m.width!=0||size.Height%m.height!=0)
                throw new InvalidDataException(sheet+" · Ungültige Zellgröße");
            int columns=size.Width/m.width,offset=0;
            foreach(var pair in m.animations) {
                if(pair.Key=="base"&&m.animations.Count>1)continue;
                int[] times=pair.Value.durations;
                clips[Label(pair.Key)]=Cells(sheet,columns,m.width,m.height,offset,times,m.width/2,m.height);
                offset+=times.Length;
            }
        }
        string KeyFor(string path) {
            var full=Path.GetFullPath(path);
            foreach(string folder in new[]{"assets","art/pixelart/exports"}) {
                var prefix=Path.GetFullPath(Path.Combine(Root,folder))+Path.DirectorySeparatorChar;
                if(full.StartsWith(prefix,StringComparison.OrdinalIgnoreCase)&&full.EndsWith(".png",StringComparison.OrdinalIgnoreCase))
                    return (folder=="assets"?"":folder+"/")+full.Substring(prefix.Length,full.Length-prefix.Length-4).Replace('\\','/');
            }
            throw new InvalidDataException("Bild liegt außerhalb des Projekts.");
        }
        void ReadExports() {
            var used=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            var manifests=Files(Root,"assets","*.json").Concat(Files(Root,"art/pixelart/exports","sheet.json"))
                .Concat(Files(Root,"art/pixelart","*.json",false).Where(f=>File.Exists(Path.Combine(Root,"assets/characters",Path.ChangeExtension(f.Name,".png")))));
            foreach(var file in manifests.OrderBy(f=>f.LastWriteTimeUtc).ThenBy(f=>f.FullName,StringComparer.Ordinal)) {
                string stem=Path.GetFileNameWithoutExtension(file.Name);
                bool named=stem.EndsWith("_clips");
                if(named)stem=stem.Substring(0,stem.Length-6);
                bool project=file.Directory.FullName.Equals(Path.GetFullPath(Path.Combine(Root,"art/pixelart")),StringComparison.OrdinalIgnoreCase);
                if(!project&&!named&&stem!="sheet"&&!File.Exists(Path.ChangeExtension(file.FullName,".png")))continue;
                var m=json.Deserialize<Manifest>(File.ReadAllText(file.FullName));
                if(m==null)throw new InvalidDataException(file.Name);
                string id=m.id??m.project??stem;
                int level=Math.Max(1,m.level);
                if(projectIds.ContainsKey(id)) {
                    var suffix=Regex.Match(id,@"-(\d+)$");
                    if(suffix.Success)level=int.Parse(suffix.Groups[1].Value);
                    id=projectIds[id];
                }
                string texture=m.sheet??m.texture??(named&&File.Exists(Path.Combine(file.DirectoryName,stem+"_sprites.png"))?stem+"_sprites.png":stem+".png");
                string sheet=KeyFor(Path.Combine(project?Path.Combine(Root,"assets/characters"):file.DirectoryName,texture));
                used.Add(sheet);
                if(!Exists(sheet))continue;
                var clips=Import(id,m.name??Title(id),m.group??"Exporte",level);
                if(m.animations!=null)ProjectClips(m,sheet,clips);
                if(m.frames!=null&&m.frames.Length>0&&!String.IsNullOrWhiteSpace(m.animation)) {
                    var cells=m.frames.Select(c=>new Frame(sheet,c.x,c.y,c.w,c.h,c.w/2,c.h,c.ms)).ToArray();
                    // A pixelart export uses a complete regular grid. A custom
                    // partial sheet can instead contain arbitrary explicit cuts.
                    var first=m.frames[0];
                    if(m.columns>0&&m.columns<=cells.Length&&first.w>0&&first.h>0&&
                        m.frames.Select((c,i)=>c.w==first.w&&c.h==first.h&&c.x==i%m.columns*c.w&&c.y==i/m.columns*c.h).All(ok=>ok)) {
                        var size=Size(sheet);
                        int rows=(cells.Length+m.columns-1)/m.columns;
                        if(size.Width%m.columns==0&&size.Height%rows==0) {
                            int w=size.Width/m.columns,h=size.Height/rows;
                            cells=Cells(sheet,m.columns,w,h,0,m.frames.Select(c=>c.ms).ToArray(),w/2,h);
                        }
                    }
                    foreach(var f in cells)Validate(f);
                    clips[Label(m.animation)]=cells;
                }
                if(m.clips!=null) {
                    var s=Size(sheet);
                    int w=m.columns>0?s.Width/m.columns:m.cell!=null?m.cell[0]:s.Width;
                    int cols=m.columns>0?m.columns:s.Width/Math.Max(1,w);
                    int rows=(m.clips.Max(t=>t.start+t.durations.Length)+cols-1)/Math.Max(1,cols);
                    int h=m.cell!=null&&w==m.cell[0]?m.cell[1]:s.Height/Math.Max(1,rows);
                    int[] pivot={w/2,h};
                    if(m.pivot!=null) {
                        pivot[0]=m.cell==null?m.pivot[0]:m.pivot[0]*w/m.cell[0];
                        pivot[1]=m.cell==null?m.pivot[1]:m.pivot[1]*h/m.cell[1];
                    }
                    foreach(var t in m.clips)clips[t.name]=Cells(sheet,cols,w,h,t.start,t.durations,pivot[0],pivot[1]);
                    if(m.laser!=null) {
                        var a=m.laser;
                        string laser=KeyFor(Path.Combine(file.DirectoryName,a.texture));
                        if(Exists(laser))clips["Laser"]=Cells(laser,a.columns,a.cell[0],a.cell[1],0,a.durations,a.cell[0]/2,a.cell[1]/2);
                    }
                }
            }
            foreach(string folder in new[]{"assets/characters","assets/figures"})
                foreach(var file in Files(Root,folder,"*.png")) {
                    string sheet=KeyFor(file.FullName);
                    if(used.Contains(sheet)||sheet.EndsWith("/sheet"))continue;
                    var size=Size(sheet);
                    string name=Path.GetFileNameWithoutExtension(file.Name);
                    bool nested=file.Directory.Parent.Name=="characters"||file.Directory.Parent.Name=="figures";
                    string id=nested?file.Directory.Name:name;
                    Import(id,Title(id),"Figuren",1)[nested?Label(name):"Grundpose"]=
                        new[]{new Frame(sheet,0,0,size.Width,size.Height,size.Width/2,size.Height,100)};
                }
        }
    }
}
