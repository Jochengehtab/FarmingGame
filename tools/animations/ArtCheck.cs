using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Windows;

namespace Morgenhain {
    // A reference travels with the artwork, so a clean checkout can detect
    // partial redraws even when there is no previous local studio session.
    static class ArtCheck {
        const string FileName="tools/animations/ArtReference.tsv";
        public static string PathFor(Catalog catalog) {return Path.Combine(catalog.Root,FileName);}

        // Hash the decoded cells, ignoring unrelated changes in shared PNGs,
        // PNG compression, playback timing and mirrored copies.
        static string Signature(Pictures pictures,Frame[] clip,SHA256 hash) {
            var bytes=new byte[clip.Sum(f=>4*f.Rect.Width*f.Rect.Height)];
            int offset=0;
            foreach(var frame in clip) {
                var rect=frame.Rect;
                int stride=4*rect.Width;
                pictures.Sheet(frame.Sheet).CopyPixels(rect,bytes,stride,offset);
                offset+=stride*rect.Height;
            }
            return Convert.ToBase64String(hash.ComputeHash(bytes),0,9);
        }

        static IEnumerable<string[]> Rows(Figure figure,Pictures pictures) {
            using(var hash=SHA256.Create()) {
                for(int l=1;l<=figure.Levels;l++)for(int d=0;d<(figure.Directions==8?5:1);d++) {
                    var clips=figure.Get(l,d);
                    var names=clips.Keys.ToArray();
                    // Index by clip name as well as position. A changed catalog
                    // must not silently pair a new clip with a different one.
                    yield return new[]{figure.Id,figure.Ranks[l-1].ToString(),d.ToString(),
                        Convert.ToBase64String(hash.ComputeHash(Encoding.UTF8.GetBytes(string.Join("\n",names))),0,9),
                        string.Join(" ",names.Select(k=>Signature(pictures,clips[k],hash)))};
                }
            }
        }

        public static void Write(Catalog catalog) {
            var pictures=new Pictures(catalog);
            var lines=catalog.All.SelectMany(f=>Rows(f,pictures)).Select(row=>string.Join("\t",row)).ToArray();
            if(lines.Length==0||catalog.Stamp!=Catalog.SourceStamp(catalog.Root))
                throw new IOException("Die Grafiken haben sich während der Prüfung geändert.");
            File.WriteAllLines(PathFor(catalog),lines,new UTF8Encoding(false));
        }

        public static string Check(Catalog catalog,Figure figure) {
            if(!File.Exists(PathFor(catalog)))return "";
            var saved=File.ReadLines(PathFor(catalog)).Where(s=>s.StartsWith(figure.Id+"\t",StringComparison.Ordinal))
                .Select(s=>s.Split('\t')).ToArray();
            if(saved.Length==0)return "";
            return Compare(figure,saved,Rows(figure,new Pictures(catalog)));
        }

        public static string Compare(Figure figure,string[][] saved,IEnumerable<string[]> rows) {
            const string layout="Neue Stufen oder Clips – bitte die Grafikreferenz prüfen.";
            var changed=new List<string>();
            var untouched=new List<string>();
            int count=0;
            foreach(var row in rows) {
                count++;
                var old=saved.FirstOrDefault(r=>r.Length==5&&r[1]==row[1]&&r[2]==row[2]);
                if(old==null||old[3]!=row[3])return layout;
                if(old[4]==row[4]){untouched.Add("weitere Ansichten");continue;}
                int direction=int.Parse(row[2]),rank=int.Parse(row[1]);
                var names=figure.Get(Array.IndexOf(figure.Ranks,rank)+1,direction).Keys.ToArray();
                var then=old[4].Split(' ');
                var now=row[4].Split(' ');
                if(then.Length!=now.Length||now.Length!=names.Length)return layout;
                for(int i=0;i<names.Length;i++) {
                    if(then[i]!=now[i])changed.Add(names[i]+" · "+figure.Angles[direction]+" · Stufe "+rank);
                    else untouched.Add(names[i]);
                }
            }
            if(count!=saved.Length)return layout;
            if(changed.Count==0||untouched.Count==0)return "";
            string pending=string.Join(", ",untouched.Distinct().OrderBy(x=>x=="Grundpose" ? 0 : x=="Laufen" ? 1 :
                x=="weitere Ansichten" ? 3 : 2).Take(3));
            return "Teiländerung bei "+changed[0]+(changed.Count==1?"":" und "+(changed.Count-1)+" weiteren Clips")+
                ". Auch "+pending+" prüfen.";
        }
    }

    sealed partial class Studio {
        int artRequest;
        async void CheckArt(Figure figure) {
            int request=++artRequest;
            var source=catalog;
            var label=Text("ArtWarning");
            label.Visibility=Visibility.Collapsed;
            if(figure==null)return;
            string result;
            try {
                await Task.Delay(150);
                if(request!=artRequest||closed)return;
                result=await Task.Run(()=>ArtCheck.Check(source,figure));
            } catch(Exception) {result="Grafikprüfung fehlgeschlagen. Bitte die Dateien prüfen und neu laden.";}
            // The first selection happens before Application.Run installs the
            // dispatcher context. Its continuation can be on a pool thread.
            label.Dispatcher.Invoke(()=>{
                if(request!=artRequest||closed||current!=figure||catalog!=source)return;
                label.Text=result;
                label.Visibility=result.Length==0?Visibility.Collapsed:Visibility.Visible;
            });
        }
    }
}
