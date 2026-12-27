using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Windows;
using System.Web.Script.Serialization;

namespace Morgenhain {
    // All coordinates are native sprite pixels relative to the game's pivot.
    sealed class Frame {
        public string Sheet;
        public Int32Rect Rect;
        public int X, Y, Ms;
        public bool Mirror;
        public Frame(string sheet,int x,int y,int w,int h,int px,int py,int ms) {
            Sheet=sheet; Rect=new Int32Rect(x,y,w,h); X=px; Y=py; Ms=ms;
        }
        public Frame Flip() {
            var copy=(Frame)MemberwiseClone();
            copy.X=Rect.Width-X;
            copy.Mirror=!Mirror;
            return copy;
        }
    }

    sealed class Figure {
        public readonly string Name, Group, Id;
        public readonly int Levels, Directions;
        public bool CompanyMember;
        public readonly List<string> Clips=new List<string>();
        public readonly Func<int,int,Dictionary<string,Frame[]>> Get;
        public string[] Angles {
            get {
                if (Directions==8) return new[]{"Vorne","Vorne links","Links","Hinten links","Hinten","Hinten rechts","Rechts","Vorne rechts"};
                if (Directions==2) return new[]{"Rechts","Links"};
                return new[]{"Ansicht"};
            }
        }
        public Figure(string id,string name,string group,int levels,int directions,Func<int,int,Dictionary<string,Frame[]>> get) {
            Name=name; Id=id; Group=group; Levels=levels; Directions=directions;
            Get=(l,d)=>{
                bool flip=directions==8 ? d>4 : d==1;
                var clips=get(l,directions==8 ? (flip?8-d:d) : 0);
                if(flip) foreach(var v in clips.Values)
                    for(int i=0;i<v.Length;i++) v[i]=v[i].Flip();
                return clips;
            };
            Clips.AddRange(Get(1,0).Keys);
        }
    }

    sealed class Catalog {
        public readonly List<Figure> All=new List<Figure>();
        public readonly string Root;
        public string PathFor(string sheet) {return Path.Combine(Root,"assets",sheet+".png");}
        readonly Dictionary<string,List<int[]>> sheets=new Dictionary<string,List<int[]>>();
        readonly Dictionary<int,int[]> lengths=new Dictionary<int,int[]>();
        static int[] Numbers(string text) {return Regex.Matches(text,@"-?\d+").Cast<Match>().Select(m=>int.Parse(m.Value)).ToArray();}

        // Mirror levelSheet() from roster_sheet.h. Read frame durations from the same
        // generated tables as the game, including nonuniform holds in idle clips.
        void ParseSheets() {
            string text=File.ReadAllText(Path.Combine(Root,"src/engine/view/roster_timing.h"));
            foreach(Match t in Regex.Matches(text,@"int timing(\d+)\[\]\s*\{([^}]+)\}")) {
                int[] ends=Numbers(t.Groups[2].Value);
                lengths[int.Parse(t.Groups[1].Value)]=ends.Select((end,i)=>end-(i==0 ? 0 : ends[i-1])).ToArray();
            }
            foreach(Match s in Regex.Matches(text,@"Sheet<(\d+)>\s+(\w+)\{[^\n]*\n([\s\S]*?)\}\}\};")) {
                string key=s.Groups[2].Value;
                int factor=key=="hero"||key=="rose"?1400:key=="marshal"||key=="eclipse"?1653:
                    key=="bee"||key=="dragonfly"||key=="brummfels"?1000:1140;
                Func<int,int> size=n=>(n*factor+500)/1000;
                int y=0;
                var rows=sheets[key]=new List<int[]>();
                foreach(Match row in Regex.Matches(s.Groups[3].Value,@"\{[^}]*?timing\d+[^}]*\}")) {
                    int[] a=Numbers(row.Value);
                    if(key!="volley") {
                        a[0]=y; a[2]=size(a[2]+12); a[3]=size(a[3]+8);
                        a[4]=size(a[4]+6); a[5]=size(a[5]+8);
                        y+=((lengths[a[6]].Length+a[1]-1)/a[1])*a[3];
                    }
                    rows.Add(a);
                }
                if(rows.Count!=int.Parse(s.Groups[1].Value))throw new InvalidDataException(key);
            }
        }
        Frame[] Timed(string role,int level,int index) {
            int[] a=sheets[role][index];
            string sheet="roster_"+role+(role=="volley"?"":"_"+level);
            return lengths[a[6]].Select((ms,i)=>new Frame(sheet,i%a[1]*a[2],a[0]+i/a[1]*a[3],
                a[2],a[3],a[4],a[5],ms)).ToArray();
        }
        static Frame[] Strip(string sheet,int columns,int w,int h,int start,int count,int ms,int baseline=0) {
            return Enumerable.Range(start,count).Select(i=>new Frame(sheet,i%columns*w,i/columns*h,
                w,h,w/2,baseline==0?h:baseline,ms)).ToArray();
        }
        void Person(string key,string name,string group,int role) {
            All.Add(new Figure(key,name,group,3,8,(l,d)=>{
                var clips=new Dictionary<string,Frame[]>();
                bool hero=role==0, marshal=role==8;
                int side=hero?90:marshal?106:73, cols=hero?13:marshal?19:28;
                Func<int,Frame> land=n=>{
                    int pos=d*13+n+(hero||marshal?0:(role-1)*78);
                    return new Frame((hero?"roster_flower_":"roster_camp_")+l,pos%cols*side,
                        (marshal?1460:0)+pos/cols*side,side,side,side/2,hero?79:marshal?93:64,90);
                };
                clips["Grundpose"]=new[]{land(0)};
                var idle=new[]{"Schmetterling","Blüten öffnen","Atmen","Lauschen","Verbeugen"};
                var attacks=new[]{"Blattklinge","Samenwurf","Rankenhieb","Bogenschuss","Sonnenaufgang"};
                for(int i=0;i<5;i++)clips["Ruhe "+(i+1)+(hero?" · "+idle[i]:"")]=Timed(key,l,d*8+i);
                clips["Laufen"]=Enumerable.Range(1,6).Select(land).ToArray();
                for(int i=0;i<(hero||marshal?5:3);i++)
                    clips["Angriff "+(i+1)+(hero?" · "+attacks[i]:"")]=i<3?Timed(key,l,d*8+5+i):Timed(hero?"rose":"eclipse",l,d*2+i-3);
                if(hero || (role>=2&&role<=4)) {
                    var spin=Enumerable.Range(7,6).Select(i=>{
                        int cell=(hero?0:(role-1)*78)+5*13+i;
                        return new Frame((hero?"roster_flower_":"roster_camp_")+l,cell%cols*side,cell/cols*side,side,side,side/2,hero?79:64,142);
                    }).ToArray();
                    clips["Drehangriff"]=spin;
                }
                int swim=hero?45:marshal?53:36;
                var water=Enumerable.Range(0,7).Select(i=>new Frame("roster_swim_"+l,(role%3*7+i)*53,
                    (role/3*5+d)*53,swim,swim,swim/2,hero?39:marshal?46:32,130)).ToArray();
                clips["Im Wasser"]=new[]{water[0]};
                clips["Schwimmen"]=water.Skip(1).ToArray();
                if(hero) {
                    var jump=new[]{land(6),land(2),land(3),land(6)};
                    int[] ms={90,300,300,140};
                    for(int i=0;i<4;i++)jump[i].Ms=ms[i];
                    clips["Sprung · Posen"]=jump;
                    // Sample the frame selections in CharacterAnimation; the live
                    // shoreline, particles and altitude belong to the game.
                    Func<Frame,int,Frame> hold=(source,time)=>new Frame(source.Sheet,source.Rect.X,source.Rect.Y,
                        source.Rect.Width,source.Rect.Height,source.X,source.Y,time);
                    clips["Ins Wasser · Posen"]=new[]{hold(land(0),20),hold(land(3),115),hold(land(4),115),hold(water[5],115),hold(water[6],115)};
                    clips["Abtauchen · Posen"]=new[]{hold(water[3],120),hold(water[4],160),hold(water[5],140),hold(water[6],160)};
                    clips["Ans Ufer · Posen"]=new[]{hold(water[0],20),hold(land(6),75),hold(land(3),75),hold(land(4),75),hold(land(0),75)};
                    clips["Ausstieg · Posen"]=new[]{hold(water[0],20),hold(water[1],75),hold(water[2],75),hold(land(3),75),hold(land(4),75)};
                    clips["Effekt · Blütenstoß"]=Strip("roster_petals",8,64,56,8,2,110,24);
                    clips["Effekt · Blütenbogen"]=Strip("roster_petals",8,64,56,0,10,110,24);
                    clips["Effekt · Sonnenaufgang"]=Strip("roster_petals",8,64,56,10,21,110,43);
                    clips["Erwachen"]=Strip("village_wake_"+l,6,104,80,0,36,90,68);
                }
                if(role<=4) {
                    var poses=Strip("roster_friends_"+l,12,64,64,role*12,12,150,56);
                    clips["Interaktion · Posen"]=poses;
                    foreach(var pair in interactions)
                        clips[pair.Key]=pair.Value.Select(t=>new Frame(poses[t[0]].Sheet,64*t[0],64*role,64,64,32,56,t[1])).ToArray();
                }
                if(marshal) {
                    clips["Effekt · Strahl"]=Timed("volley",1,0);
                    clips["Effekt · Regen"]=Timed("volley",1,1);
                }
                return clips;
            }));
        }
        readonly Dictionary<string,List<int[]>> interactions=new Dictionary<string,List<int[]>>();
        void ReadGestures() {
            var text=File.ReadAllText(Path.Combine(Root,"src/game/view/friendly_gestures.cpp"));
            string[] poses="Rest Dip Bow Low Cradle Offer Toss Out Up In High Salute".Split(' ');
            string[] titles={"Grüßen","Zurückgrüßen","Apfel anbieten","Apfel annehmen","Glühwürmchen"};
            int i=0;
            foreach(Match take in Regex.Matches(text,@"pose=at\(t,\{([\s\S]*?)\}\);")) {
                var keys=new List<int[]> {new[]{0,0}};
                foreach(Match m in Regex.Matches(take.Groups[1].Value,@"\{([\d.]+)f,(\w+)\}")) {
                    int ms=(int)Math.Round(double.Parse(m.Groups[1].Value,System.Globalization.CultureInfo.InvariantCulture)*1000);
                    keys.Last()[1]=ms;
                    keys.Add(new[]{Array.IndexOf(poses,m.Groups[2].Value),ms});
                }
                int prev=0;
                foreach(int[] p in keys.Take(keys.Count-1)){int end=p[1];p[1]-=prev;prev=end;}
                keys.Last()[1]=3800-prev;
                interactions[titles[i++]]=keys;
            }
        }

        void Boss(string id,string name,string group) {
            All.Add(new Figure(id,name,group,3,2,(l,d)=>{
                var clips=new Dictionary<string,Frame[]>();
                bool golem=id=="brummfels";
                for(int i=0;i<5;i++)clips[i==0&&!golem?"Flug":"Ruhe "+(i+1)]=Timed(id,l,i);
                if(golem){
                    clips["Fußstampfer"]=Timed(id,l,5);
                    clips["Laufen"]=Timed(id,l,6);
                    clips["Schwimmen"]=Timed(id,l,7);
                }else{
                    for(int i=0;i<3;i++)clips["Angriff "+(i+1)]=Timed(id,l,i+5);
                    for(int i=0;i<2;i++)clips["Geschoss "+(i+2)]=Timed("volley",1,(id=="bee"?2:4)+i);
                }
                return clips;
            }));
        }
        sealed class Project {
            public Dictionary<string,Animation> animations {get;set;}
        }
        sealed class Animation {
            public int[] durations {get;set;}
        }
        // MCP can serialize effects before durations. Only the clip name matters.
        internal static int[][] CompanyTiming(string json,string project,string[] keys) {
            var data=new JavaScriptSerializer {MaxJsonLength=int.MaxValue}.Deserialize<Project>(json);
            return keys.Select(key=>{
                Animation clip;
                if(data==null||data.animations==null||!data.animations.TryGetValue(key,out clip)||
                    clip==null||clip.durations==null||clip.durations.Length!=8||clip.durations.Any(t=>t<=0))
                    throw new InvalidDataException(project+" · "+key);
                return clip.durations;
            }).ToArray();
        }
        void Company(int group,int slot,string id,string name,string team) {
            string atlas="company_"+new[]{"void","motor","volt","steam"}[group]+"_";
            string project="morgenhain-"+"dmes"[group]+(slot+1).ToString("00");
            string[] keys={"idle","walk","strike","sweep","rush","swim"};
            var labels=new[]{"Ruhe","Laufen","Angriff 1 · Schlag","Angriff 2 · Schwung","Angriff 3 · Vorstoß","Schwimmen"};
            var durations=new Dictionary<int,int[][]>();
            All.Add(new Figure(id,name,team,3,2,(l,d)=>{
                if(!durations.ContainsKey(l)) {
                    var json=File.ReadAllText(Path.Combine(Root,"art/pixelart/companies",project+(l==1?"":"-"+l)+".json"));
                    durations[l]=CompanyTiming(json,project,keys);
                }
                var clips=new Dictionary<string,Frame[]>();
                for(int i=0;i<keys.Length;i++) {
                    var cells=Strip(atlas+l,24,52,52,slot*48+i*8,8,100,39);
                    for(int f=0;f<8;f++) cells[f].Ms=durations[l][i][f];
                    clips[labels[i]]=cells;
                }
                return clips;
            }) {CompanyMember=true});
        }
        public Catalog(string root) {
            Root=root;
            ParseSheets();ReadGestures();
            var players=new[]{"Blumenheld","Arbeiter","Klingenritter","Schildritter","Funkenmagier"};
            var ids=new[]{"hero","worker","blade","shield","spark","guard","archer","enemy_worker","marshal"};
            for(int i=0;i<players.Length;i++) Person(ids[i],players[i],"Heimat",i);
            string roster=File.ReadAllText(Path.Combine(Root,"src/game/model/village_roster.h"));
            var companies=Regex.Matches(roster,@"static constexpr Company \w+\{\{([\s\S]+?)\}\};");
            var factions=new[]{"Dunkler Marschall","Brummfels","Elektrobiene","Dampflibelle"};
            for(int g=0;g<4;g++) {
                if(g==0) Person("marshal",factions[g],factions[g],8);
                else Boss(new[]{"","brummfels","bee","dragonfly"}[g],factions[g],factions[g]);
                var members=Regex.Matches(companies[g].Groups[1].Value,@"L::(\w+),").Cast<Match>().Skip(1).ToList();
                if(members.Count!=10)throw new InvalidDataException(factions[g]);
                for(int n=0;n<members.Count;n++){
                    string id=members[n].Groups[1].Value;
                    Company(g,n,id,id.Replace("ae","ä").Replace("oe","ö").Replace("ue","ü"),factions[g]);
                }
            }
            Extras();
            Person(ids[5],"Hornwache","Reserve",5);
            Person(ids[6],"Bogenschütze","Reserve",6);
            Person(ids[7],"Pilzsammler","Reserve",7);
        }


        void Extras() {
            for(int i=0;i<2;i++) {
                int n=i;
                All.Add(new Figure("builder"+i,"Bauarbeiter "+(i+1),"Dorfleben",1,2,(l,d)=>new Dictionary<string,Frame[]> {
                    {"Ruhe",Strip("village_builders",8,48,48,n*24,8,220,42)},
                    {"Laufen",Strip("village_builders",8,48,48,n*24+8,8,90,42)},
                    {"Reparatur",Strip("village_builders",8,48,48,n*24+16,8,140,42)},
                    {"Holz schlagen",Strip("village_axes",8,48,48,n*8,8,140,42)}
                }));
            }
            string[] trades={"Mühle","Sägewerk","Schmiede"};
            for(int i=0;i<3;i++) {
                int n=i;
                All.Add(new Figure("trade"+i,"Handel · "+trades[i],"Dorfleben",3,2,(l,d)=>{
                    var rest=Strip("village_trade_"+l,12,50,50,n*12+8,2,950,47); rest[1].Ms=850;
                    return new Dictionary<string,Frame[]> {{"Ruhe",rest},{"Laufen",Strip("village_trade_"+l,12,50,50,n*12,8,90,47)}};
                }));
            }
            All.Add(new Figure("scout","Späher","Dorfleben",1,8,(l,d)=>new Dictionary<string,Frame[]> {
                {"Ruhe",Strip(d==2?"scout_side_idle":"character_animation",4,32,32,d>=3?32:0,4,200,30)},
                {"Laufen",Strip("character_animation",4,32,32,d>=3?36:4,8,100,30)},
                {"Angriff",Strip("scout_combat",6,48,40,d>=3?6:0,6,150,34)},
                {"Schwimmen",Strip("character_animation",4,32,32,16,8,130,28)}
            }));
            string[] sites={"hall","barracks","mine","tower","depot","rival_hall","rival_barracks","rival_mine",
                "rival_tower","rival_depot","wall","hut","post1","post2","post3"};
            string[] names={"Rathaus","Kaserne","Mine","Wachturm","Erzlager","Rathaus","Kaserne","Mine",
                "Wachturm","Erzlager","Mauer","Bauarbeiterhütte","Mühle","Sägewerk","Schmiede"};
            int[,] cells={{0,0,102,91},{0,92,76,63},{78,92,69,54},{104,0,68,87}};
            for(int i=0;i<sites.Length;i++) {
                int k=i;
                All.Add(new Figure(sites[i],names[i],i>=5&&i<=9?"Gegnergebäude":"Gebäude",20,1,(level,d)=>{
                    int l=level-1,b=k%5,enemy=k/5;
                    Frame[] rest=Enumerable.Range(0,k==10?1:8).Select(f=>{
                        if(k==10)return new Frame("village_walls",64*(l%7),84*(l/7),64,84,32,64,160);
                        if(k==11)return new Frame("village_builder_hut",72*f,l*60,72,60,36,60,160);
                        if(k>=12) {
                            int cell=l*3+k-12;
                            return new Frame("village_posts",64*(8*(cell%2)+f),64*(cell/2),64,64,32,60,160);
                        }
                        if(b==4)return new Frame("village_depot",81*(8*enemy+f),68*l,81,68,40,68,160);
                        return new Frame("village_motion",174*(8*enemy+f)+cells[b,0],156*l+cells[b,1],
                            cells[b,2],cells[b,3],cells[b,2]/2,cells[b,3],160);
                    }).ToArray();
                    var clips=new Dictionary<string,Frame[]> {
                        {"Normal",rest},{"Einsturz",Strip("collapse_"+sites[k]+"_"+(1+l/5),8,128,120,(l%5)*16,16,80,96)}
                    };
                    if(k==0||k==5){
                        clips["Einschlag"]=Strip("village_hall_impact",5,160,128,0,18,80,100);
                        int row=new[]{0,1,1,1,2,2,3,3,3,4,4,4,5,5,6,7,7,8,9,10}[l]+enemy*11;
                        clips["Fahne · Windwechsel"]=Enumerable.Range(0,24).Select(f=>new Frame("village_wind",102*(f%8),638*(f/8)+22*row,102,22,51,22,160)).ToArray();
                    }
                    if(k==11) clips["Rauch"]=Strip("village_hut_smoke",8,32,32,0,32,100);
                    return clips;
                }));
            }
            All.Add(new Figure("cart","Lore","Transport",20,1,(l,d)=>{
                var clips=new Dictionary<string,Frame[]>();
                for(int n=0;n<4;n++)clips["Drehung · "+new[]{"leer","⅓","⅔","voll"}[n]]=Strip("mine_cart_"+l,8,32,32,n*32,32,90,23);
                for(int n=0;n<2;n++)clips["Räder "+(n+1)]=Strip("mine_cart_"+l,8,32,32,128+n*4,4,100,23);
                return clips;
            }));
            All.Add(new Figure("gate","Bahnübergang","Transport",1,1,(l,d)=>{
                var clips=new Dictionary<string,Frame[]>();
                for(int n=0;n<4;n++){
                    var a=Strip("mine_crossing",16,40,48,(1+n)*16,16,90,31);
                    var b=Strip("mine_crossing",16,40,48,(5+n)*16,16,90,31);
                    clips["Schranke "+(n+1)]=a.Concat(a.Skip(1).Take(12).Reverse()).Select((cell,f)=>f/2%2==0?cell:b[cell.Rect.X/40]).ToArray();
                }
                return clips;
            }));
            All.Add(new Figure("airship","Luftschiff","Transport",1,2,(l,d)=>new Dictionary<string,Frame[]> {
                {"Flug",Strip("airship",3,72,48,0,8,80,45)}
            }));
            All.Add(new Figure("story","Erinnerungen","Geschichte",1,1,(l,d)=>new Dictionary<string,Frame[]> {
                {"Signal",Enumerable.Range(0,8).Select(f=>new Frame("story_beat",96*(f%3),32*(f/3),32,32,16,16,100)).ToArray()},
                {"Entscheidung",Strip("story_override",4,240,96,0,16,110)},
                {"Schacht",Enumerable.Range(0,12).Select(f=>new Frame("story_shaft",52*(f%4),16+160*(f/4),52,128,26,128,70)).ToArray()},
                {"Glut",Strip("village_embers",6,112,88,0,32,100,82)}
            }));
        }
    }
}
