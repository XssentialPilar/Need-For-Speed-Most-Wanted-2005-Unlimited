"""Read-only local dashboard for the Most Wanted Unlimited texture workers."""

import argparse
from datetime import datetime
import json
import os
from pathlib import Path
import time
import tkinter as tk
from tkinter import font, ttk

import psutil

from run_texture_jobs import WORK


STATES = {
    "verified_fidesr": "Color verificado",
    "verified_shadow": "Sombra verificada",
    "ready_fidesr": "En cola · FiDeSR",
    "ready_shadow": "En cola · DXT3",
    "review_pbr_material": "Material PBR",
    "review_map_role": "Mapa de material",
    "review_shader_or_ui": "Shader o interfaz",
    "review_texture_content": "Revisión visual",
    "review_format_or_scale": "Formato o escala",
    "review_alpha": "Canal alfa",
    "review_uv_wrap": "Repetición UV",
    "review_render_quality": "Control de calidad",
    "review_shadow": "Cobertura de sombra",
}
PHASES = {
    "inventory": "Leyendo texturas originales",
    "preparing": "Preparando el lote",
    "gpu": "Esperando GPU y memoria",
    "loading": "Cargando FiDeSR",
    "fidesr": "Remasterizando con FiDeSR",
    "cache": "Guardando resultados del modelo",
    "stitch": "Uniendo bloques de la textura",
    "encode": "Codificando DDS y mipmaps",
    "shadow": "Reconstruyendo el canal alfa",
    "disk": "Esperando espacio para guardar el banco",
    "verify": "Verificando y guardando el banco",
    "complete": "Cola aprobada terminada",
    "error": "El trabajo encontró un error",
}
FILTERS = ("Todos", "En proceso", "En cola", "Verificadas", "Por revisar")
BACKGROUND = "#101318"
PANEL = "#1a2129"
TEXT = "#eef3f8"
MUTED = "#a6b6c6"
ACCENTS = ("#f9bb6d", "#69d4cc", "#91b7ff")


def number(value):
    return f"{value:,}".replace(",", ".")


def alive(pid):
    return isinstance(pid, int) and pid > 0 and psutil.pid_exists(pid)


class JsonFiles:
    def __init__(self, root):
        self.root = root
        self.cache = {}

    def read(self, name):
        file = self.root / name
        timestamp, previous = self.cache.get(name, (0, {}))
        try:
            updated = file.stat().st_mtime_ns
            if updated != timestamp:
                previous = json.loads(file.read_text("utf-8"))
                self.cache[name] = (updated, previous)
        except (OSError, ValueError):
            pass
        return previous


def snapshot(files):
    catalog = files.read("production/progress.json")
    indexed = catalog.get("textures") or files.read("Originales/inventory.json").get("records", [])
    shadow = files.read("shadow-pilot/shadow-progress.json")
    shadow_done = set(shadow.get("verified", files.read("shadow-pilot/shadow-pilot.json")))
    shadow_ready = set(shadow.get("ready", []))
    shadow_review = shadow.get("review", {})
    supervisor = files.read("supervisor.json")
    healthy = alive(supervisor.get("pid")) and time.time() - supervisor.get("time", 0) < 10
    jobs = supervisor.get("jobs", {}) if healthy else {}
    stages = {}
    active = set()
    for name, directory in (("color", "production"), ("shadow", "shadow-pilot")):
        live = files.read(directory + "/live.json")
        job = jobs.get(name, {})
        running = alive(job.get("pid")) or alive(live.get("pid")) and live.get("phase") not in {"complete", "error"}
        current = live.get("current") if running and alive(live.get("pid")) else None
        if current:
            active.add(current["id"])
        stages[name] = {"live": live, "job": job, "running": running, "current": current}
    rows = []
    color_done = color_ready = 0
    for entry in indexed:
        key = entry["id"]
        state = entry.get("status", "review_texture_content")
        color_done += state == "verified_fidesr"
        color_ready += state == "ready_fidesr"
        if key in shadow_done:
            state = "verified_shadow"
        elif key in shadow_ready:
            state = "ready_shadow"
        elif key in shadow_review:
            state = "review_shadow"
        size = entry.get("size") or [entry["width"], entry["height"]]
        rows.append((key, entry.get("name") or "Textura sin nombre", entry["source"], size,
                     state, key in active, entry["archive"], shadow_review.get(key) or entry.get("quality_error")))
    return {"healthy": healthy, "stages": stages, "rows": rows, "active": active,
            "color_done": color_done, "color_ready": color_ready, "shadow_done": len(shadow_done),
            "shadow_ready": len(shadow_ready), "shadow_total": shadow.get("total", len(shadow_done)),
            "shadow_review": len(shadow_review), "protected": catalog.get("protected_8k_bank",
                files.read("Originales/inventory.json").get("protected_8k_bank", 0))}


class Dashboard:
    def __init__(self, window, directory):
        self.window, self.directory = window, directory
        self.files = JsonFiles(directory)
        self.visible = {}
        self.window.title("Most Wanted Unlimited · Remaster de texturas")
        window.geometry("1220x790")
        window.minsize(850, 600)
        window.configure(background=BACKGROUND)
        font.nametofont("TkDefaultFont", root=window).configure(family="Segoe UI", size=10)
        window.option_add("*TCombobox*Listbox.background", PANEL)
        window.option_add("*TCombobox*Listbox.foreground", TEXT)
        self.styles()

        shell = ttk.Frame(window, padding=(22, 18), style="Base.TFrame")
        shell.pack(fill="both", expand=True)
        header = ttk.Frame(shell, style="Base.TFrame")
        header.pack(fill="x", pady=(0, 14))
        ttk.Label(header, text="Remaster de texturas", style="Title.TLabel").pack(side="left")
        self.health = tk.StringVar()
        ttk.Label(header, textvariable=self.health, style="Base.TLabel").pack(side="right", pady=5)
        metrics = ttk.Frame(shell, style="Base.TFrame")
        metrics.pack(fill="x", pady=(0, 14))
        metrics.columnconfigure((0, 1, 2), weight=1, uniform="metrics")
        self.cards = [self.card(metrics, index, label) for index, label in
                      enumerate(("Color · FiDeSR", "Sombras · DXT3", "Inventario general"))]

        toolbar = ttk.Frame(shell, style="Base.TFrame")
        toolbar.pack(fill="x", pady=(0, 8))
        self.search, self.origin, self.mode = tk.StringVar(), tk.StringVar(value="Todas"), tk.StringVar(value="Todos")
        ttk.Label(toolbar, text="Buscar", style="Base.TLabel").pack(side="left", padx=(0, 8))
        field = ttk.Entry(toolbar, textvariable=self.search, width=23)
        field.pack(side="left", padx=(0, 10), ipady=3)
        window.bind("<Control-f>", lambda _: field.focus_set())
        for variable, values in ((self.mode, FILTERS), (self.origin, ("Todas", "PC", "Xbox 360"))):
            ttk.Combobox(toolbar, textvariable=variable, state="readonly", values=values, width=13
                         ).pack(side="left", padx=(0, 8), ipady=2)
        ttk.Button(toolbar, text="Resultados", command=self.open_results).pack(side="right")
        ttk.Button(toolbar, text="Ir a activa", command=self.go_to_active).pack(side="right", padx=7)

        pane = ttk.Frame(shell, style="Base.TFrame")
        pane.pack(fill="both", expand=True)
        self.table = ttk.Treeview(pane, columns=("texture", "id", "source", "size", "status"), show="headings",
                                  selectmode="browse")
        for key, title, width, minimum in (
                ("texture", "Textura", 330, 228), ("id", "ID", 96, 84),
                ("source", "Origen", 112, 87), ("size", "Resolución", 220, 142), ("status", "Estado", 236, 149)):
            self.table.heading(key, text=title, anchor="w")
            self.table.column(key, width=width, minwidth=minimum, stretch=key in {"texture", "status"})
        self.table.tag_configure("odd", background="#161c23")
        self.table.tag_configure("active", background="#284154", foreground="#e5f7ff")
        self.table.tag_configure("verified", foreground="#94dfc2")
        scrollbar = ttk.Scrollbar(pane, orient="vertical", command=self.table.yview)
        self.table.configure(yscrollcommand=scrollbar.set)
        self.table.pack(side="left", fill="both", expand=True)
        scrollbar.pack(side="right", fill="y")
        self.footer = tk.StringVar()
        ttk.Label(shell, textvariable=self.footer, style="Base.TLabel").pack(anchor="w", pady=(8, 0))
        self.table.bind("<<TreeviewSelect>>", lambda _: self.description())
        for variable in (self.search, self.origin, self.mode):
            variable.trace_add("write", lambda *_: self.refresh_table())
        self.tick()

    def styles(self):
        style = ttk.Style(self.window)
        style.theme_use("clam")
        style.configure("Base.TFrame", background=BACKGROUND)
        style.configure("Card.TFrame", background=PANEL)
        style.configure("Title.TLabel", font=("Bahnschrift", 23, "bold"), background=BACKGROUND, foreground=TEXT)
        style.configure("Base.TLabel", background=BACKGROUND, foreground=MUTED)
        style.configure("Card.TLabel", background=PANEL, foreground=TEXT, font=("Segoe UI", 11, "bold"))
        style.configure("Info.TLabel", background=PANEL, foreground=MUTED)
        for index, accent in enumerate(ACCENTS):
            style.configure(f"Count{index}.TLabel", font=("Bahnschrift", 24, "bold"),
                            background=PANEL, foreground=accent)
            style.configure(f"Metric{index}.Horizontal.TProgressbar", background=accent, troughcolor="#303b48",
                            bordercolor="#303b48", lightcolor=accent, darkcolor=accent)
        style.configure("TEntry", fieldbackground="#1e2731", foreground=TEXT, insertcolor=TEXT,
                        bordercolor="#394856", lightcolor="#394856", darkcolor="#394856")
        style.configure("TCombobox", fieldbackground="#1e2731", foreground=TEXT, arrowcolor=TEXT,
                        background="#263440", bordercolor="#394856")
        style.map("TCombobox", fieldbackground=[("readonly", "#1e2731")], foreground=[("readonly", TEXT)])
        style.configure("TButton", background="#273847", foreground=TEXT, bordercolor="#405468", padding=(11, 5))
        style.map("TButton", background=[("active", "#3c5368")])
        style.configure("Treeview", background="#131920", fieldbackground="#131920",
                        foreground=TEXT, rowheight=28, borderwidth=0)
        style.configure("Treeview.Heading", background="#253440", foreground=TEXT, relief="flat",
                        font=("Segoe UI", 10, "bold"), padding=(7, 7))
        style.map("Treeview", background=[("selected", "#3c5871")], foreground=[("selected", "#ffffff")])

    def card(self, parent, index, title):
        frame = ttk.Frame(parent, padding=(14, 10), style="Card.TFrame")
        frame.grid(row=0, column=index, sticky="nsew", padx=(0 if index == 0 else 5, 0 if index == 2 else 5))
        ttk.Label(frame, text=title, style="Card.TLabel").pack(anchor="w")
        count, line, detail = (tk.StringVar() for _ in range(3))
        ttk.Label(frame, textvariable=count, style=f"Count{index}.TLabel").pack(anchor="w", pady=(3, 1))
        bar = ttk.Progressbar(frame, mode="determinate", style=f"Metric{index}.Horizontal.TProgressbar")
        bar.pack(fill="x", pady=(1, 7))
        ttk.Label(frame, textvariable=line, style="Info.TLabel").pack(anchor="w", fill="x")
        label = ttk.Label(frame, textvariable=detail, style="Info.TLabel", justify="left")
        label.pack(anchor="w", fill="x", pady=(3, 0))
        frame.bind("<Configure>", lambda event: label.configure(wraplength=max(180, event.width - 29)))
        return count, line, detail, bar

    def metrics(self, index, done, total, line, detail):
        count, message, status, bar = self.cards[index]
        count.set(f"{number(done)} / {number(total)}")
        message.set(line)
        status.set(detail)
        bar.configure(value=done, maximum=max(total, 1))

    def stage_text(self, stage):
        job, live = stage["job"], stage["live"]
        if job.get("state") == "retry":
            return "Reintento automático", f"Intento {job.get('retries', 0) + 1} de 3"
        if job.get("state") == "error" or live.get("phase") == "error" and not stage["running"]:
            return "Proceso detenido por un error", "Consulta worker.log en la carpeta de resultados."
        if not stage["running"]:
            return ("Cola aprobada terminada" if job.get("state") == "complete" else "Proceso inactivo"), ""
        current = stage["current"]
        if current:
            identity = current.get("name") or current["id"]
            tile = f" · bloque {current['tile']}/{current['tiles']}" if "tile" in current else ""
            return PHASES.get(live.get("phase"), "Procesando") + tile, f"{identity} · {current['source']}"
        phase = live.get("phase") if alive(live.get("pid")) else "inventory"
        return PHASES.get(phase, "Preparando el lote"), ""

    def tick(self):
        self.data = data = snapshot(self.files)
        running = any(s["running"] for s in data["stages"].values())
        state = "Trabajando" if running else "En espera de trabajo aprobado" if data["healthy"] else "Supervisor inactivo"
        last_event = max((s["live"].get("time", 0) for s in data["stages"].values()), default=0)
        detail = f"  ·  Último evento {datetime.fromtimestamp(last_event):%H:%M:%S}" if last_event else ""
        self.health.set(state + detail)
        done, ready = data["color_done"], data["color_ready"]
        line, detail = self.stage_text(data["stages"]["color"])
        self.metrics(0, done, done + ready, f"{number(ready)} en cola · {line}", detail)
        line, detail = self.stage_text(data["stages"]["shadow"])
        self.metrics(1, data["shadow_done"], data["shadow_total"],
                     f"{number(data['shadow_ready'])} en cola · {line}", detail)
        total = len(data["rows"])
        verified = done + data["shadow_done"]
        review = max(0, total - verified - ready - data["shadow_ready"])
        self.metrics(2, verified, total, f"{number(review)} requieren revisión",
                     f"{number(data['protected'])} texturas del paquete 8K protegido")
        self.refresh_table()
        self.window.after(400, self.tick)

    def refresh_table(self):
        phrase, origin, mode = self.search.get().casefold().strip(), self.origin.get(), self.mode.get()
        visible = {}
        for row in self.data["rows"]:
            key, name, source, size, state, active, archive, error = row
            if origin != "Todas" and source != origin or phrase and phrase not in f"{name} {key} {archive}".casefold():
                continue
            group = "En proceso" if active else ("Verificadas" if state.startswith("verified") else
                      "En cola" if state.startswith("ready") else "Por revisar")
            if mode != "Todos" and mode != group:
                continue
            width, height = size
            dimensions = f"{width} × {height}"
            if state.startswith("verified"):
                dimensions += f"  →  {width * 4} × {height * 4}"
            label = "En proceso" if active else STATES.get(state, state)
            tag = "active" if active else "verified" if group == "Verificadas" else "odd" if len(visible) % 2 else ""
            visible[key] = ((name, key, source, dimensions, label), tag, archive, error)
        if list(visible) != list(self.visible):
            selected = self.table.selection()
            self.table.delete(*self.table.get_children())
            for key, (values, tag, _, _) in visible.items():
                self.table.insert("", "end", iid=key, values=values, tags=(tag,))
            if selected and selected[0] in visible:
                self.table.selection_set(selected[0])
        else:
            for key, (values, tag, archive, error) in visible.items():
                if self.visible[key] != (values, tag, archive, error):
                    self.table.item(key, values=values, tags=(tag,))
        self.visible = visible
        self.description()

    def description(self):
        selected = self.table.selection()
        if selected and selected[0] in self.visible:
            _, _, archive, error = self.visible[selected[0]]
            self.footer.set(f"Archivo fuente  {archive}" + (f" · {error}" if error else ""))
        else:
            self.footer.set(f"{number(len(self.visible))} texturas en la vista")

    def go_to_active(self):
        for stage in self.data["stages"].values():
            if stage["current"]:
                self.search.set("")
                self.origin.set("Todas")
                self.mode.set("En proceso")
                key = stage["current"]["id"]
                if self.table.exists(key):
                    self.table.see(key)
                    self.table.selection_set(key)
                return

    def open_results(self):
        target = self.directory / "Remasterizadas"
        os.startfile(target if target.is_dir() else self.directory)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, default=WORK)
    args = parser.parse_args()
    root = tk.Tk()
    Dashboard(root, args.work.resolve())
    root.mainloop()


if __name__ == "__main__":
    main()
