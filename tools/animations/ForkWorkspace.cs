using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

namespace Morgenhain {
    // Copies can run together, but a publication must not split a snapshot.
    // The fork sees uncommitted artwork without sharing the game's Git index.
    sealed class ForkWorkspace : IDisposable {
        static readonly System.Threading.ReaderWriterLockSlim gate=new System.Threading.ReaderWriterLockSlim();
        readonly string jobs;
        readonly string source,job;
        public readonly string Root;
        public bool Keep;
        public bool Company {get {return regions.Keys.Any(k=>k.StartsWith(@"assets\company_"));}}
        readonly Dictionary<string,string> original=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string,byte[]> sheets=new Dictionary<string,byte[]>(StringComparer.OrdinalIgnoreCase);
        readonly Dictionary<string,HashSet<Int32Rect>> regions;
        public static Dictionary<string,HashSet<Int32Rect>> Regions(Catalog data,Note note) {
            var result=new Dictionary<string,HashSet<Int32Rect>>(StringComparer.OrdinalIgnoreCase);
            var figure=data.All.FirstOrDefault(x=>x.Id==note.Figure);
            if(figure==null)return result;
            for(int l=1;l<=figure.Levels;l++)for(int d=0;d<(figure.Directions==8?5:1);d++)
                foreach(var clip in figure.Get(l,d).Values)foreach(var f in clip) {
                    var path=data.Relative(f.Sheet).Replace('/','\\');
                    if(!result.ContainsKey(path))result[path]=new HashSet<Int32Rect>();
                    result[path].Add(f.Rect);
                }
            return result;
        }
        public ForkWorkspace(string root,Dictionary<string,HashSet<Int32Rect>> regions,string scratch=null) {
            jobs=scratch??Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                "Morgenhain","Animationen","Forks");
            this.regions=regions??new Dictionary<string,HashSet<Int32Rect>>();
            source=Path.GetFullPath(root);
            job=Path.Combine(jobs,Guid.NewGuid().ToString("N"));
            Root=Path.Combine(job,"game");
            try {
                Directory.CreateDirectory(Root);
                gate.EnterReadLock();
                try {
                    var dirs=new HashSet<string>();
                    using(var sha=SHA256.Create())foreach(var path in Files(source)) {
                        string dest=Path.Combine(Root,path),src=Path.Combine(source,path);
                        string dir=Path.GetDirectoryName(dest);
                        if(dirs.Add(dir))Directory.CreateDirectory(dir);
                        var bytes=File.ReadAllBytes(src);
                        File.WriteAllBytes(dest,bytes);
                        if(path.EndsWith("sheet.json"))File.SetLastWriteTimeUtc(dest,File.GetLastWriteTimeUtc(src));
                        if(!Managed(path))continue;
                        original.Add(path,Convert.ToBase64String(sha.ComputeHash(bytes)));
                        if(this.regions.ContainsKey(path))sheets[path]=bytes;
                    }
                } finally {gate.ExitReadLock();}
                Directory.CreateDirectory(Path.Combine(Root,"assets"));
            } catch {Dispose();throw;}
        }
        bool Managed(string path) {
            if(path.StartsWith(@"art\pixelart\")) {
                if(path.Contains(@"\exports\"))return regions.ContainsKey(path)||
                    (path.EndsWith(@"\sheet.json")&&regions.ContainsKey(Path.ChangeExtension(path,".png")));
                return path.EndsWith(".json",StringComparison.OrdinalIgnoreCase);
            }
            return path.StartsWith("assets\\")||path.StartsWith("src\\")||
                path.StartsWith("tests\\")||path.StartsWith("tools\\");
        }
        static IEnumerable<string> Files(string root,string relative="") {
            string path=Path.Combine(root,relative);
            foreach(var info in new DirectoryInfo(path).EnumerateFileSystemInfos()) {
                string name=info.Name;
                if(name.StartsWith(".")||name=="__pycache__"||name=="reviews"||name=="node_modules"||name=="build")continue;
                if(relative=="tools"&&name=="devlog-studio"||relative.StartsWith("tools")&&(name=="bin"||name=="obj"))continue;
                if(relative==""&&!new[]{"assets","art","src","tests","tools","AGENTS.md","CMakeLists.txt","README.md"}.Contains(name))continue;
                if((info.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("Verknüpfung im Projekt ausgelassen. "+info.FullName);
                string child=Path.Combine(relative,name);
                if(info is DirectoryInfo) {
                    foreach(var nested in Files(root,child))yield return nested;
                } else if(!new[]{".exe",".dll",".tmp",".pyc",".jsonl",".gz",".wav",".pdb"}.Contains(info.Extension.ToLowerInvariant()))
                    yield return child;
            }
        }
        static string Hash(string path) {
            if(!File.Exists(path))return null;
            using(var sha=SHA256.Create())using(var file=File.OpenRead(path))return Convert.ToBase64String(sha.ComputeHash(file));
        }
        static IOException Conflict(string path) {
            return new IOException("Konflikt bei "+path+". Die Fassung im Spiel bleibt erhalten.");
        }
        public bool HasChanges() {
            return Files(Root).Where(Managed).Union(original.Keys,StringComparer.OrdinalIgnoreCase).Any(path=>{
                string before;original.TryGetValue(path,out before);
                return Hash(Path.Combine(Root,path))!=before;
            });
        }
        sealed class Change {
            public string Path,Target,Before,After,Backup,Staged;
        }
        void SafeTarget(string path) {
            for(string check=path;check!=source;check=Path.GetDirectoryName(check)) {
                if(String.IsNullOrEmpty(check)||!check.StartsWith(source+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))
                    throw new IOException("Datei außerhalb des Projekts.");
                if((File.Exists(check)||Directory.Exists(check))&&(File.GetAttributes(check)&FileAttributes.ReparsePoint)!=0)
                    throw Conflict(path);
            }
        }
        public void Publish(string reported,Action<ChangeReport> accepted) {
            if(String.IsNullOrWhiteSpace(reported))throw new InvalidDataException("Keine aktualisierte Datei gemeldet.");
            string expected=Path.GetFullPath(Path.Combine(Root,reported));
            gate.EnterWriteLock();
            try {
                var changes=new List<Change>();
                bool confirmed=false;
                foreach(string path in Files(Root).Where(Managed).Union(original.Keys,StringComparer.OrdinalIgnoreCase)) {
                    string fork=Path.Combine(Root,path),target=Path.Combine(source,path);
                    string baseline;original.TryGetValue(path,out baseline);
                    string next=Hash(fork);
                    if(next==baseline)continue;
                    if(next!=null&&String.Equals(fork,expected,StringComparison.OrdinalIgnoreCase))confirmed=true;
                    SafeTarget(target);
                    string current=Hash(target);
                    if(current==next)continue;
                    var change=new Change{Path=path,Target=target,Before=current,Backup=Path.Combine(job,"original-"+changes.Count)};
                    if(next!=null) {
                        change.Staged=Path.Combine(job,"ready-"+changes.Count);
                        if(current==baseline)File.Copy(fork,change.Staged);
                        else if(current!=null&&sheets.ContainsKey(path))
                            MergeCells(path,sheets[path],File.ReadAllBytes(target),File.ReadAllBytes(fork),regions[path],change.Staged);
                        else throw Conflict(path);
                        change.After=Hash(change.Staged);
                    } else if(current!=baseline)throw Conflict(path);
                    changes.Add(change);
                }
                if(!confirmed)throw new InvalidDataException("Dateiänderung nicht bestätigt. "+reported);
                var report=new ChangeReport{Files=changes.Select(c=>
                    (c.Before==null?"Neu":c.After==null?"Gelöscht":"Geändert")+" · "+c.Path.Replace('\\','/')).ToArray()};
                foreach(var c in changes) {
                    HashSet<Int32Rect> cells;
                    if(c.Before==null||c.After==null||!regions.TryGetValue(c.Path,out cells))continue;
                    // Compare the live file with the merged result. A sibling fork may
                    // have published different cells since this workspace was copied.
                    int w,h,x,y;
                    var before=ReadPixels(File.ReadAllBytes(c.Target),out w,out h);
                    var after=ReadPixels(File.ReadAllBytes(c.Staged),out x,out y);
                    if(w!=x||h!=y)continue;
                    var edits=new HashSet<Int32Rect>(cells.Where(r=>Changed(before,after,w,h,r)));
                    if(edits.Count!=0)report.cells.Add(c.Path.Replace('\\','/'),edits);
                }
                var done=new Stack<Change>();
                try {
                    foreach(var c in changes) {
                        SafeTarget(c.Target);
                        if(Hash(c.Target)!=c.Before)throw Conflict(c.Path);
                        Directory.CreateDirectory(Path.GetDirectoryName(c.Target));
                        if(c.Before==null)File.Move(c.Staged,c.Target);
                        else if(c.After==null)File.Move(c.Target,c.Backup);
                        else File.Replace(c.Staged,c.Target,c.Backup);
                        done.Push(c);
                        if(c.Before!=null&&Hash(c.Backup)!=c.Before)throw Conflict(c.Path);
                    }
                    // Reload and durably record success before the server may delete the fork.
                    accepted(report);
                } catch {
                    foreach(var c in done) {
                        if(Hash(c.Target)!=c.After)continue;
                        if(c.Before==null)File.Move(c.Target,c.Staged);
                        else if(c.After==null)File.Move(c.Backup,c.Target);
                        else File.Replace(c.Backup,c.Target,null);
                    }
                    throw;
                }
            } finally {gate.ExitWriteLock();}
        }
        static bool Changed(byte[] a,byte[] b,int w,int h,Int32Rect r) {
            if(r.X<0||r.Y<0||r.X>w-r.Width||r.Y>h-r.Height)return false;
            for(int row=r.Y;row<r.Y+r.Height;row++) {
                int start=(row*w+r.X)*4;
                for(int i=start;i<start+r.Width*4;i++)if(a[i]!=b[i])return true;
            }
            return false;
        }
        static byte[] ReadPixels(byte[] bytes,out int width,out int height) {
            using(var stream=new MemoryStream(bytes)) {
                var image=new PngBitmapDecoder(stream,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
                var bitmap=new FormatConvertedBitmap(image.Frames[0],PixelFormats.Bgra32,null,0);
                width=bitmap.PixelWidth;height=bitmap.PixelHeight;
                var pixels=new byte[checked(width*height*4)];
                bitmap.CopyPixels(pixels,width*4,0);
                return pixels;
            }
        }
        // Assemble complete, already exported cells only. Two different edits
        // inside one cell conflict even if they touched different pixels.
        internal static void MergeCells(string path,byte[] baseline,byte[] live,byte[] fork,
            IEnumerable<Int32Rect> cells,string dest) {
            int w,h,x,y;
            var before=ReadPixels(baseline,out w,out h);
            var current=ReadPixels(live,out x,out y);
            if(x!=w||y!=h)throw Conflict(path);
            var proposed=ReadPixels(fork,out x,out y);
            if(x!=w||y!=h)throw Conflict(path);
            var seen=(byte[])before.Clone();
            foreach(var r in cells) {
                if(r.X<0||r.Y<0||r.X>w-r.Width||r.Y>h-r.Height)throw Conflict(path);
                bool edited=false,external=false,same=true;
                for(int row=r.Y;row<r.Y+r.Height;row++) {
                    int start=(row*w+r.X)*4;
                    for(int i=start;i<start+r.Width*4;i++) {
                        edited|=proposed[i]!=before[i];
                        external|=current[i]!=before[i];
                        same&=current[i]==proposed[i];
                    }
                }
                if(!edited)continue;
                if(external&&!same)throw Conflict(path);
                for(int row=r.Y;row<r.Y+r.Height;row++) {
                    int start=(row*w+r.X)*4;
                    Buffer.BlockCopy(proposed,start,current,start,r.Width*4);
                    Buffer.BlockCopy(proposed,start,seen,start,r.Width*4);
                }
            }
            if(!seen.SequenceEqual(proposed))throw Conflict(path);
            var png=new PngBitmapEncoder();
            png.Frames.Add(BitmapFrame.Create(BitmapSource.Create(w,h,96,96,PixelFormats.Bgra32,null,current,w*4)));
            using(var output=File.Create(dest))png.Save(output);
            var check=ReadPixels(File.ReadAllBytes(dest),out x,out y);
            if(x!=w||y!=h||!current.SequenceEqual(check))throw new IOException("Bildvergleich fehlgeschlagen. "+path);
        }
        public void Dispose() {
            if(Keep||!Directory.Exists(job))return;
            try {
                var folder=new DirectoryInfo(job);
                Guid id;
                if(folder.Parent.FullName==jobs&&Guid.TryParseExact(folder.Name,"N",out id)&&!Linked(folder))
                    folder.Delete(true);
            } catch(IOException) {} catch(UnauthorizedAccessException) {}
        }
        static bool Linked(DirectoryInfo dir) {
            return (dir.Attributes&FileAttributes.ReparsePoint)!=0||dir.EnumerateDirectories().Any(Linked);
        }
    }
}
