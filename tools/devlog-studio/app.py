"""Desktop editor for FarmingGame devlogs."""
import copy
import json
import os
from pathlib import Path
import queue
import secrets
import subprocess
import tempfile
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import motion_text
import music
import studio


class App:
    def __init__(self, root):
        self.root = root
        root.title("FarmingGame · Devlog Studio")
        root.geometry("1050x780")
        root.minsize(820, 650)
        self.project = studio.new_project()
        self.path = None
        self.selected = None
        self.proposals = []
        self.events = queue.Queue()
        self.cancel = threading.Event()
        self.worker = None
        self.preview_dir = tempfile.TemporaryDirectory(prefix="farming-devlog-", ignore_cleanup_errors=True)
        self.title = tk.StringVar()
        self.video_style = tk.StringVar()
        self.text_style = tk.StringVar()
        self.brand = tk.StringVar()
        self.hook = tk.StringVar()
        self.cta = tk.StringVar()
        self.music_style = tk.StringVar()
        self.music_seed = tk.StringVar()
        self.length = tk.StringVar()
        self.base = tk.StringVar()
        self.end = tk.StringVar()
        self.build = tk.StringVar(value=studio.default_build())
        self.duration = tk.StringVar(value="5")
        self.scene_type = tk.StringVar(value=next(iter(studio.SCENES.values()))[0])
        self.format = tk.StringVar(value="9x16")
        self.status = tk.StringVar(value="Bereit")
        self.controls = []

        style = ttk.Style(root)
        style.configure("Heading.TLabel", font=("Segoe UI", 17, "bold"))
        outer = ttk.Frame(root, padding=16)
        outer.pack(fill="both", expand=True)
        header = ttk.Frame(outer)
        header.pack(fill="x")
        ttk.Label(header, text="Devlog Studio", style="Heading.TLabel").pack(side="left")
        self.button(header, "Neu", self.new)
        self.button(header, "Öffnen", self.open)
        self.button(header, "Speichern", self.save)

        self.field(outer, "Videotitel", self.title)
        self.field(outer, "Spiel-Build", self.build, ("Auswählen", self.choose_build))
        notebook = ttk.Notebook(outer)
        notebook.pack(fill="both", expand=True, pady=6)
        scenes_tab = ttk.Frame(notebook, padding=8)
        settings = ttk.Frame(notebook, padding=12)
        notebook.add(settings, text="Shorts & Musik")
        notebook.add(scenes_tab, text="Szenen & Git")

        presentation = ttk.LabelFrame(settings, text="Video-Stil und Schriftzüge", padding=10)
        presentation.pack(fill="x")
        row = ttk.Frame(presentation)
        row.pack(fill="x", pady=4)
        ttk.Label(row, text="Stil").pack(side="left", padx=(0, 8))
        style_box = self.control(ttk.Combobox(row, textvariable=self.video_style, state="readonly",
                                             values=list(studio.VIDEO_STYLES.values())))
        style_box.pack(side="left", fill="x", expand=True)
        style_box.bind("<<ComboboxSelected>>", lambda _event: self.update_length())
        row = ttk.Frame(presentation)
        row.pack(fill="x", pady=4)
        ttk.Label(row, text="Schrift & Animation").pack(side="left", padx=(0, 8))
        self.control(ttk.Combobox(row, textvariable=self.text_style, state="readonly",
                                 values=list(motion_text.STYLES.values()))).pack(side="left", fill="x", expand=True)
        self.field(presentation, "Spielname", self.brand)
        self.field(presentation, "Hook (Einstieg)", self.hook, ("Hook-Idee", self.suggest_hook))
        self.field(presentation, "CTA (Abschluss)", self.cta)
        ttk.Label(presentation, text="Im Social-Stil beginnt direkt das Gameplay. Der Hook, kurze Szenentexte und der Abschluss erscheinen nacheinander.",
                  wraplength=850).pack(anchor="w", pady=4)

        soundtrack = ttk.LabelFrame(settings, text="Eigene Musik generieren", padding=10)
        soundtrack.pack(fill="x", pady=10)
        row = ttk.Frame(soundtrack)
        row.pack(fill="x")
        ttk.Label(row, text="Musikstil").pack(side="left", padx=(0, 8))
        self.control(ttk.Combobox(row, textvariable=self.music_style, state="readonly",
                                 values=list(music.STYLES.values()))).pack(side="left", fill="x", expand=True)
        self.button(row, "Musik anhören", self.start_music_preview)
        self.field(soundtrack, "Melodie-Seed", self.music_seed, ("Neue Melodie", self.new_melody))
        ttk.Label(soundtrack, text="Der Seed speichert deine Melodie. Der Generator komponiert und synthetisiert die Musik lokal.",
                  wraplength=850).pack(anchor="w", pady=4)

        publish = ttk.LabelFrame(settings, text="Social-Short", padding=10)
        publish.pack(fill="x")
        ttk.Label(publish, text="Empfehlung zum Testen: 12–20 Sekunden, sofort eine sichtbare Aktion, kurze Schriftzüge und eine konkrete Frage. Vergleiche anschließend Wiedergabezeit und Abbrüche.",
                  wraplength=850).pack(anchor="w")
        self.button(publish, "Post-Text kopieren", self.copy_post_text)

        git = ttk.LabelFrame(scenes_tab, text="Git-Änderungen", padding=8)
        git.pack(fill="x", pady=8)
        row = ttk.Frame(git)
        row.pack(fill="x")
        for label, variable in (("Von", self.base), ("Bis", self.end)):
            ttk.Label(row, text=label).pack(side="left", padx=4)
            self.control(ttk.Entry(row, textvariable=variable, width=19)).pack(side="left", fill="x", expand=True)
        self.button(row, "Seit letztem Export", self.last_export)
        self.button(row, "Einlesen", self.read_git)
        self.proposal_list = self.control(tk.Listbox(git, height=3, exportselection=False))
        self.proposal_list.pack(fill="x", pady=4)
        self.proposal_list.bind("<<ListboxSelect>>", self.show_evidence)
        self.evidence = tk.Text(git, height=4, wrap="word", state="disabled")
        self.evidence.pack(fill="x")
        self.button(git, "Vorschlag übernehmen", self.accept_proposal)

        body = ttk.Panedwindow(scenes_tab, orient="horizontal")
        body.pack(fill="both", expand=True, pady=4)
        left = ttk.LabelFrame(body, text="Szenenfolge", padding=8)
        right = ttk.LabelFrame(body, text="Szene bearbeiten", padding=8)
        body.add(left, weight=1)
        body.add(right, weight=2)
        self.scene_list = self.control(tk.Listbox(left, exportselection=False, height=6))
        self.scene_list.pack(fill="both", expand=True)
        self.scene_list.bind("<<ListboxSelect>>", self.select_scene)
        actions = ttk.Frame(left)
        actions.pack(fill="x")
        self.button(actions, "Entfernen", self.remove)
        self.button(actions, "↓", lambda: self.move(1))
        self.button(actions, "↑", lambda: self.move(-1))
        add = ttk.Frame(left)
        add.pack(fill="x")
        self.control(ttk.Combobox(add, textvariable=self.scene_type, state="readonly",
                                 values=[item[0] for item in studio.SCENES.values()])).pack(side="left", fill="x", expand=True)
        self.button(add, "+", self.add)
        ttk.Label(right, text="Einblendung").pack(anchor="w")
        self.caption = self.control(tk.Text(right, wrap="word", height=5))
        self.caption.pack(fill="both", expand=True)
        self.field(right, "Dauer (3–30 Sekunden)", self.duration)
        formats = ttk.Frame(right)
        formats.pack(fill="x", pady=4)
        self.control(ttk.Combobox(formats, textvariable=self.format, state="readonly",
                                 values=list(studio.FORMATS), width=7)).pack(side="left")
        self.button(formats, "Szene ansehen", self.start_preview)

        footer = ttk.Frame(outer)
        footer.pack(fill="x", pady=(8, 0))
        self.button(footer, "Beide Videos exportieren", self.start_export)
        self.stop = ttk.Button(footer, text="Abbrechen", command=self.cancel.set, state="disabled")
        self.stop.pack(side="right", padx=4)
        ttk.Label(footer, textvariable=self.length).pack(side="left", padx=(0, 8))
        self.progress = ttk.Progressbar(footer)
        self.progress.pack(fill="x", expand=True, side="left", padx=(0, 8))
        ttk.Label(outer, textvariable=self.status, wraplength=950).pack(anchor="w")
        self.load(self.project)
        self.duration.trace_add("write", lambda *_args: self.update_length())
        root.after(100, self.poll)
        root.protocol("WM_DELETE_WINDOW", self.close)

    def control(self, widget):
        self.controls.append((widget, widget.cget("state")))
        return widget

    def button(self, parent, label, action):
        button = self.control(ttk.Button(parent, text=label, command=lambda: self.safe(action)))
        button.pack(side="right", padx=3, pady=3)
        return button

    def field(self, parent, label, variable, extra=None):
        row = ttk.Frame(parent)
        row.pack(fill="x", pady=3)
        ttk.Label(row, text=label).pack(side="left", padx=(0, 8))
        if extra:
            self.button(row, *extra)
        self.control(ttk.Entry(row, textvariable=variable)).pack(side="left", fill="x", expand=True)

    def safe(self, action):
        try:
            action()
        except Exception as error:
            messagebox.showerror("Devlog Studio", str(error), parent=self.root)

    def load(self, project):
        studio.validate(project)
        self.project = project
        self.title.set(project["title"])
        self.video_style.set(studio.VIDEO_STYLES[project.get("style", "classic")])
        self.text_style.set(motion_text.STYLES[project.get("text_style", "pop")])
        self.brand.set(project.get("brand", studio.DEFAULT_BRAND))
        self.hook.set(project.get("hook", studio.DEFAULT_HOOK))
        self.cta.set(project.get("cta", studio.DEFAULT_CTA))
        self.music_style.set(music.STYLES[project.get("music_style", "off")])
        self.music_seed.set(str(project.get("music_seed", 0)))
        self.base.set(project.get("base", "HEAD^"))
        self.end.set(project.get("end", "HEAD"))
        self.selected = None
        self.proposals = []
        self.proposal_list.delete(0, "end")
        self.set_evidence("")
        self.refresh(0)

    def commit_edit(self):
        if self.selected is not None:
            seconds = int(self.duration.get())
            if not 3 <= seconds <= 30:
                raise ValueError("Die Dauer muss zwischen 3 und 30 Sekunden liegen.")
            scene = self.project["scenes"][self.selected]
            scene.update(text=self.caption.get("1.0", "end-1c"), seconds=seconds)
        try:
            seed = int(self.music_seed.get())
        except ValueError:
            raise ValueError("Der Musik-Seed muss eine ganze Zahl sein.") from None
        if not 0 <= seed < 2**32:
            raise ValueError("Der Musik-Seed muss zwischen 0 und 4294967295 liegen.")
        self.project.update(title=self.title.get(), base=self.base.get(), end=self.end.get(),
                            style=next(key for key, label in studio.VIDEO_STYLES.items() if label == self.video_style.get()),
                            text_style=next(key for key, label in motion_text.STYLES.items() if label == self.text_style.get()),
                            brand=self.brand.get(), hook=self.hook.get(), cta=self.cta.get(),
                            music_style=next(key for key, label in music.STYLES.items() if label == self.music_style.get()),
                            music_seed=seed)
        self.update_length()

    def update_length(self):
        seconds = sum(scene["seconds"] for scene in self.project["scenes"])
        if self.video_style.get() == studio.VIDEO_STYLES["classic"]:
            seconds += 2
        if self.selected is not None:
            try:
                seconds += int(self.duration.get()) - self.project["scenes"][self.selected]["seconds"]
            except ValueError:
                pass
        self.length.set(f"{seconds} s · {studio.FPS} FPS")

    def suggest_hook(self):
        if self.project["scenes"]:
            self.hook.set(studio.suggested_hook(self.project["scenes"][0]["id"], self.hook.get()))

    def new_melody(self):
        self.music_seed.set(str(secrets.randbits(32)))

    def copy_post_text(self):
        self.commit_edit()
        studio.validate(self.project)
        self.root.clipboard_clear()
        self.root.clipboard_append(studio.post_text(self.project))
        self.status.set("Post-Text kopiert")

    def refresh(self, index):
        self.scene_list.delete(0, "end")
        for scene in self.project["scenes"]:
            self.scene_list.insert("end", f"{studio.SCENES[scene['id']][0]} · {scene['seconds']} s")
        self.selected = index if 0 <= index < len(self.project["scenes"]) else None
        self.caption.delete("1.0", "end")
        if self.selected is not None:
            self.scene_list.selection_set(index)
            scene = self.project["scenes"][index]
            self.caption.insert("1.0", scene["text"])
            self.duration.set(str(scene["seconds"]))
        self.update_length()

    def select_scene(self, _event):
        choice = self.scene_list.curselection()
        if not choice or choice[0] == self.selected:
            return
        try:
            self.commit_edit()
        except Exception as error:
            self.scene_list.selection_clear(0, "end")
            if self.selected is not None:
                self.scene_list.selection_set(self.selected)
            messagebox.showerror("Szene", str(error))
            return
        self.refresh(choice[0])

    def add(self):
        self.commit_edit()
        key = next(key for key, scene in studio.SCENES.items() if scene[0] == self.scene_type.get())
        self.project["scenes"].append({"id": key, "text": studio.SCENES[key][1], "seconds": studio.SCENES[key][2]})
        self.refresh(len(self.project["scenes"]) - 1)

    def remove(self):
        if self.selected is not None:
            index = self.selected
            del self.project["scenes"][index]
            self.refresh(min(index, len(self.project["scenes"]) - 1))

    def move(self, offset):
        self.commit_edit()
        if self.selected is None:
            return
        index = self.selected + offset
        scenes = self.project["scenes"]
        if 0 <= index < len(scenes):
            scenes[self.selected], scenes[index] = scenes[index], scenes[self.selected]
            self.refresh(index)

    def new(self):
        if messagebox.askyesno("Neues Projekt", "Aktuelles Projekt schließen und neues Beispiel öffnen?"):
            self.path = None
            self.load(studio.new_project())

    def open(self):
        name = filedialog.askopenfilename(filetypes=[("Devlog-Projekt", "*.json")])
        if name:
            project = json.loads(Path(name).read_text(encoding="utf-8"))
            self.load(project)
            self.path = Path(name)

    def save(self):
        self.commit_edit()
        studio.validate(self.project)
        if self.path is None:
            name = filedialog.asksaveasfilename(defaultextension=".json", filetypes=[("Devlog-Projekt", "*.json")])
            if not name:
                return False
            self.path = Path(name)
        studio.save_project(self.path, self.project)
        self.status.set(f"Gespeichert · {self.path}")
        return True

    def choose_build(self):
        name = filedialog.askopenfilename(title="FarmingGame-Build auswählen")
        if name:
            self.build.set(name)

    def last_export(self):
        self.base.set(self.project.get("last_export") or "HEAD^")
        self.end.set("HEAD")

    def read_git(self):
        self.commit_edit()
        self.proposals, unmatched = studio.suggestions(self.base.get(), self.end.get())
        self.proposal_list.delete(0, "end")
        for proposal in self.proposals:
            self.proposal_list.insert("end", studio.SCENES[proposal["id"]][0] + " · " + proposal["text"])
        self.set_evidence("Ohne Szenenzuordnung:\n" + "\n".join(unmatched) if unmatched else "Keine weiteren Änderungen.")
        self.unmatched = unmatched

    def set_evidence(self, text):
        self.evidence.configure(state="normal")
        self.evidence.delete("1.0", "end")
        self.evidence.insert("1.0", text)
        self.evidence.configure(state="disabled")

    def show_evidence(self, _event):
        selection = self.proposal_list.curselection()
        if selection:
            text = self.proposals[selection[0]]["evidence"]
            if self.unmatched:
                text += "\n\nOhne Szenenzuordnung:\n" + "\n".join(self.unmatched)
            self.set_evidence(text)

    def accept_proposal(self):
        self.commit_edit()
        selected = self.proposal_list.curselection()
        if not selected:
            return
        proposal = self.proposals[selected[0]]
        for index, scene in enumerate(self.project["scenes"]):
            if scene["id"] == proposal["id"]:
                scene["evidence"] = proposal["evidence"]
                self.refresh(index)
                return
        self.project["scenes"].append(copy.deepcopy(proposal))
        self.refresh(len(self.project["scenes"]) - 1)

    def start_preview(self):
        self.commit_edit()
        if self.selected is None:
            return
        project = copy.deepcopy(self.project)
        index = self.selected
        scene = project["scenes"][index]
        build, fmt = self.build.get(), self.format.get()
        studio.dependencies(build, project)
        output = Path(self.preview_dir.name) / f"preview-{len(list(Path(self.preview_dir.name).glob('*.mp4')))}.mp4"
        self.start_worker(lambda: (studio.preview(build, scene, fmt, output, self.cancel, project, index), output),
                          "preview", f"Vorschau · {fmt}")

    def start_music_preview(self):
        self.commit_edit()
        studio.validate(self.project)
        if self.project["music_style"] == "off":
            raise ValueError("Bitte einen Musikstil auswählen.")
        project = copy.deepcopy(self.project)
        output = Path(self.preview_dir.name) / f"music-{len(list(Path(self.preview_dir.name).glob('*.wav')))}.wav"
        self.start_worker(lambda: (studio.render_music(project, output, self.cancel), output),
                          "preview", "Musik wird komponiert")

    def start_export(self):
        self.commit_edit()
        studio.validate(self.project)
        studio.dependencies(self.build.get(), self.project)
        if self.path is None and not self.save():
            return
        directory = filedialog.askdirectory(title="Video-Ausgabeordner wählen", initialdir=self.path.parent)
        if not directory:
            return
        names = [Path(directory) / f"{self.path.stem}-{fmt}.mp4" for fmt in studio.FORMATS]
        if any(name.exists() for name in names) and not messagebox.askyesno(
                "Videos ersetzen", "Vorhandene Videos nach erfolgreichem Export ersetzen?"):
            return
        project, build, path = copy.deepcopy(self.project), self.build.get(), self.path
        self.start_worker(lambda: studio.export(build, project, path, directory, self.cancel,
                                                lambda *args: self.events.put(("progress", args))),
                          "export", "Export wird vorbereitet")

    def start_worker(self, action, kind, status):
        self.cancel.clear()
        for widget, _state in self.controls:
            widget.configure(state="disabled")
        self.stop.configure(state="normal")
        self.progress.configure(value=0)
        self.status.set(status)

        def work():
            try:
                self.events.put((kind, action()))
            except studio.Cancelled:
                self.events.put(("cancelled", None))
            except Exception as error:
                self.events.put(("error", str(error)))

        self.worker = threading.Thread(target=work, daemon=True)
        self.worker.start()

    def poll(self):
        while not self.events.empty():
            kind, data = self.events.get()
            if kind == "progress":
                done, total, status = data
                self.progress.configure(maximum=total, value=done)
                self.status.set(status)
                continue
            self.worker = None
            for widget, state in self.controls:
                widget.configure(state=state)
            self.stop.configure(state="disabled")
            if kind == "error":
                self.status.set("Fehler")
                messagebox.showerror("Devlog Studio", data)
            elif kind == "cancelled":
                self.status.set("Abgebrochen")
            elif kind == "preview":
                self.status.set("Vorschau fertig")
                self.safe(lambda: self.play(data[1]))
            elif kind == "export":
                self.project = data[0]
                self.last_export()
                self.status.set("Export abgeschlossen · " + str(data[1][0].parent))
                messagebox.showinfo("Export abgeschlossen", "\n".join(map(str, data[1])))
        self.root.after(100, self.poll)

    def play(self, path):
        if os.name == "nt":
            os.startfile(path)
        else:
            subprocess.Popen(["open" if os.sys.platform == "darwin" else "xdg-open", str(path)])

    def close(self):
        if self.worker:
            if messagebox.askyesno("Aufnahme läuft", "Aufnahme abbrechen?"):
                self.cancel.set()
            return
        self.preview_dir.cleanup()
        self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    App(window)
    window.mainloop()
