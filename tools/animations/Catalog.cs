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
        public readonly int[] Ranks;
        public bool CompanyMember;
        public readonly bool RepairStages;
        static readonly string[] phases={"Defekt","Geflickt","Fast repariert","Intakt","Verbessert","Vollausbau"};
        public string RankName(int rank) {
            return "Stufe "+rank+(RepairStages?" · "+phases[rank-1]:"");
        }
        public readonly List<string> Clips=new List<string>();
        public readonly Func<int,int,Dictionary<string,Frame[]>> Get;
        public string[] Angles {
            get {
                if (Directions==8) return new[]{"Vorne","Vorne links","Links","Hinten links","Hinten","Hinten rechts","Rechts","Vorne rechts"};
                if (Directions==2) return new[]{"Rechts","Links"};
                return new[]{"Ansicht"};
            }
        }
        public Figure(string id,string name,string group,int levels,int directions,Func<int,int,Dictionary<string,Frame[]>> get,int[] ranks=null) {
            Name=name; Id=id; Group=group; Levels=levels; Directions=directions;
            Ranks=ranks??Enumerable.Range(1,levels).ToArray();
            Get=(l,d)=>{
                bool flip=directions==8 ? d>4 : d==1;
                var clips=get(l,directions==8 ? (flip?8-d:d) : 0);
                return flip?clips.ToDictionary(pair=>pair.Key,pair=>pair.Value.Select(f=>f.Flip()).ToArray()):clips;
            };
            var initial=Get(1,0);
            Clips.AddRange(initial.Keys);
            RepairStages=Ranks.SequenceEqual(Enumerable.Range(1,6))&&initial.Values.Any(clip=>clip.Length>0&&
                (clip[0].Sheet.StartsWith("roster_")||clip[0].Sheet.StartsWith("company_")||clip[0].Sheet.StartsWith("village_trade_")));
        }
    }

    sealed partial class Catalog {
        public readonly List<Figure> All=new List<Figure>();
        public readonly string Root;
        public string Relative(string sheet) {return (sheet.StartsWith("art/pixelart/exports/")?"":"assets/")+sheet+".png";}
        public string PathFor(string sheet) {return Path.Combine(Root,Relative(sheet));}
        readonly Dictionary<string,List<int[]>> sheets=new Dictionary<string,List<int[]>>();
        readonly Dictionary<int,int[]> lengths=new Dictionary<int,int[]>();
        int[] shieldIdle;
        static int[] Numbers(string text) {return Regex.Matches(text,@"-?\d+").Cast<Match>().Select(m=>int.Parse(m.Value)).ToArray();}

        // Mirror levelSheet() from roster_sheet.h. Read frame durations from the same
        // generated tables as the game, including nonuniform holds in idle clips.
        void ParseSheets() {
            string text=ReadSource("src/engine/view/roster_timing.h");
            var endsFront=Numbers(Regex.Match(ReadSource("src/engine/view/shield_idle.h"),@"shieldIdleEnds\[\]\{([^}]+)").Groups[1].Value);
            shieldIdle=endsFront.Select((end,i)=>end-(i==0?0:endsFront[i-1])).ToArray();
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
                    if(key!="volley"&&Ranked(key)) {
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
            if(!sheets.ContainsKey(role)||index>=sheets[role].Count)return new Frame[0];
            int[] a=sheets[role][index];
            string sheet="roster_"+role+(level==0||role=="volley"?"":"_"+level);
            if(role=="shield"&&index==0&&shieldIdle.Length>0)
                return shieldIdle.Select((ms,i)=>new Frame(sheet,i*a[2],a[0],a[2],a[3],a[4],a[5],ms)).ToArray();
            return lengths[a[6]].Select((ms,i)=>new Frame(sheet,i%a[1]*a[2],a[0]+i/a[1]*a[3],
                a[2],a[3],a[4],a[5],ms)).ToArray();
        }
        static Frame[] Strip(string sheet,int columns,int w,int h,int start,int count,int ms,int baseline=0) {
            return Enumerable.Range(start,count).Select(i=>new Frame(sheet,i%columns*w,i/columns*h,
                w,h,w/2,baseline==0?h:baseline,ms)).ToArray();
        }
        void Person(string key,string name,string group,int role) {
            if(!sheets.ContainsKey(key))return;
            var ranks=Levels("roster_"+key);
            if(ranks.Length==0)return;
            All.Add(new Figure(key,name,group,ranks.Length,8,(l,d)=>{
                l=ranks[l-1];
                var clips=new Dictionary<string,Frame[]>();
                if(!Exists("roster_"+key+"_"+l))return clips;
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
                int stride=sheets[key].Count/5;
                for(int i=0;i<5;i++)clips["Ruhe "+(i+1)+(hero?" · "+idle[i]:"")]=Timed(key,l,d*stride+i);
                clips["Laufen"]=Enumerable.Range(1,6).Select(land).ToArray();
                for(int i=0;i<(hero||marshal?5:3);i++)
                    clips["Angriff "+(i+1)+(hero?" · "+attacks[i]:"")]=i<3?Timed(key,l,d*stride+5+i):Timed(hero?"rose":"eclipse",l,d*2+i-3);
                for(int i=8;i<stride;i++)clips["Animation "+(i+1)]=Timed(key,l,d*stride+i);
                for(int i=stride*5;i<sheets[key].Count;i++)clips["Zusatz "+(i-stride*5+1)]=Timed(key,l,i);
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
                clips["Im Wasser"]=key=="shield" && l<=4 && d==0 && Exists("roster_shield_float_"+l)
                    ? Enumerable.Range(0,12).Select(i=>new Frame("roster_shield_float_"+l,i%4*36,i/4*36,36,36,18,32,160)).ToArray()
                    : new[]{water[0]};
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
                    // The atlas stores hand sockets by pose, not in playback order.
                    // Show the knight waving, saluting and bowing without moving any sockets.
                    if(key=="shield" && l<=4 && d==0) {
                        int[] order={0,3,4,5,6,10,7,8,9,8,7,8,11,8,6,5,3,0,1,2,1,0};
                        int[] ms={350,110,100,120,110,100,150,120,150,120,150,120,520,120,110,110,110,170,130,310,130,310};
                        clips["Interaktion · Posen"]=order.Select((index,i)=>
                            new Frame(poses[index].Sheet,64*index,64*role,64,64,32,56,ms[i])).ToArray();
                    } else clips["Interaktion · Posen"]=poses;
                    foreach(var pair in interactions)
                        clips[pair.Key]=pair.Value.Select(t=>new Frame(poses[t[0]].Sheet,64*t[0],64*role,64,64,32,56,t[1])).ToArray();
                }
                if(marshal) {
                    clips["Effekt · Strahl"]=Timed("volley",1,0);
                    clips["Effekt · Regen"]=Timed("volley",1,1);
                }
                return clips;
            },ranks));
        }
        readonly Dictionary<string,List<int[]>> interactions=new Dictionary<string,List<int[]>>();
        void ReadGestures() {
            var text=ReadSource("src/game/view/friendly_gestures.cpp");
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
                interactions[i<titles.Length?titles[i]:"Geste "+(i+1)]=keys;
                i++;
            }
        }

        void Boss(string id,string name,string group) {
            if(!sheets.ContainsKey(id))return;
            var ranks=Levels("roster_"+id);
            if(ranks.Length==0)return;
            All.Add(new Figure(id,name,group,ranks.Length,2,(l,d)=>{
                l=ranks[l-1];
                var clips=new Dictionary<string,Frame[]>();
                if(!Exists("roster_"+id+"_"+l))return clips;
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
                for(int i=8;i<sheets[id].Count;i++)clips["Animation "+(i+1)]=Timed(id,l,i);
                return clips;
            },ranks));
        }
        sealed class Project {
            public int width {get;set;}
            public int height {get;set;}
            public Dictionary<string,Animation> animations {get;set;}
        }
        sealed class Animation {
            public int[] durations {get;set;}
        }
        public Catalog(string root,bool empty=false) {
            Root=Path.GetFullPath(root);
            if(empty)return;
            Stamp=SourceStamp(Root);
            ParseSheets();ReadGestures();
            var players=new[]{"Blumenheld","Arbeiter","Klingenritter","Schildritter","Funkenmagier"};
            var ids=new[]{"hero","worker","blade","shield","spark","guard","archer","enemy_worker","marshal"};
            for(int i=0;i<players.Length;i++) Person(ids[i],players[i],"Heimat",i);
            ReadCompanies();
            Extras();
            Person(ids[5],"Hornwache","Reserve",5);
            Person(ids[6],"Bogenschütze","Reserve",6);
            Person(ids[7],"Pilzsammler","Reserve",7);
            foreach(string role in sheets.Keys.Except(ids).Except(new[]{"eclipse","rose","bee","dragonfly","brummfels","volley"})) {
                bool ranked=Ranked(role);
                int[] ranks=ranked?Levels("roster_"+role):new[]{1};
                All.Add(new Figure(role,Title(role),"Kader",ranks.Length,2,(l,d)=>Enumerable.Range(0,sheets[role].Count)
                    .ToDictionary(i=>"Animation "+(i+1),i=>Timed(role,ranked?ranks[l-1]:0,i)),ranks));
            }
            ReadExports();
            PrepareFigures();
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
            var tradeRanks=Levels("village_trade");
            for(int i=0;tradeRanks.Length>0&&i<trades.Length;i++) {
                int n=i;
                All.Add(new Figure("trade"+i,"Handel · "+trades[i],"Dorfleben",tradeRanks.Length,2,(l,d)=>{
                    l=tradeRanks[l-1];
                    var rest=Strip("village_trade_"+l,12,50,50,n*12+8,2,950,47); rest[1].Ms=850;
                    return new Dictionary<string,Frame[]> {{"Ruhe",rest},{"Laufen",Strip("village_trade_"+l,12,50,50,n*12,8,90,47)}};
                },tradeRanks));
            }
            All.Add(new Figure("scout","Späher","Dorfleben",1,8,(l,d)=>new Dictionary<string,Frame[]> {
                {"Ruhe",Strip(d==2?"scout_side_idle":"character_animation",4,32,32,d>=3?32:0,4,200,30)},
                {"Laufen",Strip("character_animation",4,32,32,d>=3?36:4,8,100,30)},
                {"Angriff",Strip("scout_combat",6,48,40,d>=3?6:0,6,150,34)},
                {"Schwimmen",Strip("character_animation",4,32,32,16,8,130,28)}
            }));
            string[] sites={"hall","barracks","mine","tower","depot","rival_hall","rival_barracks","rival_mine",
                "rival_tower","rival_depot","wall","hut","post1","post2","post3","infirmary","boathouse"};
            string[] names={"Rathaus","Kaserne","Mine","Wachturm","Erzlager","Rathaus","Kaserne","Mine",
                "Wachturm","Erzlager","Mauer","Bauarbeiterhütte","Mühle","Sägewerk","Schmiede","Heilhütte","Bootshütte"};
            int[,] cells={{0,0,102,91},{0,92,76,63},{78,92,69,54},{104,0,68,87}};
            for(int i=0;i<sites.Length;i++) {
                int k=i;
                All.Add(new Figure(sites[i],names[i],i>=5&&i<=9?"Gegnergebäude":"Gebäude",20,1,(level,d)=>{
                    int l=level-1,b=k%5,enemy=k/5;
                    Frame[] rest=Enumerable.Range(0,k==10?1:8).Select(f=>{
                        if(k==10)return new Frame("village_walls",64*(l%7),84*(l/7),64,84,32,64,160);
                        if(k==11)return new Frame("village_builder_hut",72*f,l*60,72,60,36,60,160);
                        if(sites[k]=="infirmary")return new Frame("village_infirmary",80*f,l*68,80,68,40,68,160);
                        if(sites[k]=="boathouse")return new Frame("village_boathouse",72*f,l*60,72,60,36,60,160);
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
                        int row=new[]{0,1,1,1,2,2,3,3,3,4,5,5,6,7,7,8,9,9,10,10}[l]+enemy*11;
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
            All.Add(new Figure("depot_lift","Erzlager · Greifer","Transport",20,1,(level,d)=>{
                int winch=level>=15?2:level>=8?1:0;
                return new Dictionary<string,Frame[]> {
                    {"Erz entladen",Strip("depot_lift",15,42,44,winch*15,15,60-2*(level-1),39)}
                };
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
