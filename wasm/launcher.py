#!/usr/bin/env python3
"""HamClock Launcher for the browser (WebAssembly) build.

Pick a screen size and a backend, press Start HamClock, and HamClock opens in your web browser.
The launcher runs the chosen size's devserver.py and shows its output, together with HamClock's
own, in the window. Stop HamClock stops devserver.py; the HamClock tab then says so.

Needs only Python 3 with tkinter, which python.org's installers for macOS and Windows include.
Run it from the folder holding the size folders (800x480/, 1600x960/, ...):

    python3 launcher.py
"""

import json, os, pathlib, queue, re, runpy, subprocess, sys, threading, time, webbrowser

MISSING_TK = """\
This launcher needs Python's tkinter, which this Python doesn't have.
  - macOS and Windows: the installers from https://www.python.org include it.
  - Homebrew Python:   brew install python-tk
  - Debian / Ubuntu:   sudo apt install python3-tk
Or run HamClock without the launcher:
  cd 1600x960 && python3 devserver.py     then open http://localhost:8000/
"""
try:
    import tkinter as tk
    from tkinter import ttk, messagebox, filedialog
    from tkinter.scrolledtext import ScrolledText
except ImportError:
    sys.exit(MISSING_TK)

APP = 'HamClock Launcher (Universal/WebAssembly)'
REPO = 'https://github.com/openhamclock/hamclock'
README = REPO + '/blob/main/wasm/README.md'      # the browser build's guide
LICENSES = REPO + '/blob/main/licenses/README.md'
LATEST_RELEASE = REPO + '/releases/latest'        # has the user guide as a PDF of its own
SIZES = ['800x480', '1600x960', '2400x1440', '3200x1920']
BACKENDS = [                                # (setting, label, host:port)
    ('ohb', 'Open HamClock Backend (ohb.hamclock.app:80)', 'ohb.hamclock.app:80'),
    ('hamclock.com', 'hamclock.com (hamclock.com:80)', 'hamclock.com:80'),
    ('custom', 'Custom Open HamClock Backend', None),
]
CUSTOM_HINT = 'e.g. anopenhamclockserver.com:80'
HERE = os.path.dirname(os.path.abspath(__file__))
FROZEN = getattr(sys, 'frozen', False)      # packed by PyInstaller (windows/build_msix.ps1)

# lines from devserver.py worth knowing about
ACCESS_LINE = re.compile(r'^\S+ - - \[[^]]*\] "(GET|HEAD) \S+ HTTP/[\d.]+" (200|304) ')
PAGE_LINE = re.compile(r'^PAGE (?:dis)?connected \((\d+) open\)')
PROBLEM_LINE = re.compile(r'refused|failed|error|Traceback|Can not listen|Is another HamClock|'
                          r'RESTful API off', re.I)
REST_ON_LINE = re.compile(r"^HamClock's RESTful API: (http://\S+)\s+\(listening on (\S+)\)")
REST_OFF_LINE = re.compile(r'^RESTful API off: (.*)')
REST_IDLE = 'Its address shows here and in the status line while HamClock runs.'
OPEN_NO_TAB = re.compile(r'^OPEN: no HamClock tab open to show (\S+)$')
REST_PAGES = [('ADIF Log…', 'adif.html'), ('Hunted Parks…', 'parks.html'), ('Antennas…', 'antennas.html')]
REST_SETTINGS = 'REST Server Settings…'
LOCAL_DEVICES = 'Local Devices…'
KEEP_AWAKE = 'Keep Screen On'
LOCAL_INTRO = ("HamClock reaches rigctld, rotctld, flrig and gpsd on this computer or your network by "
               "itself, on their usual ports (4532, 4533, 12345 and 2947): just set them up in "
               "HamClock's Setup. Add anything else on this computer or your network here, one "
               "host:port per line, as you entered it in Setup: one of those on another port, or a "
               "DX cluster node, for example.")


def find_builds():
    """{size: folder} for each size folder next to this launcher, or where builds go in a source
    tree: build/ in HamClock's wasm/ folder, dist/ in hamclock-wasm"""
    for base in (HERE, os.path.join(HERE, 'build'), os.path.join(HERE, 'dist'),
                 os.path.join(HERE, '..', 'dist')):
        found = {s: os.path.join(base, s) for s in SIZES
                 if os.path.isfile(os.path.join(base, s, 'hamclock.wasm'))
                 and os.path.isfile(os.path.join(base, s, 'devserver.py'))}
        if found:
            return found
    return {}


def settings_path():
    if sys.platform == 'darwin':
        d = os.path.expanduser('~/Library/Application Support/HamClock WebAssembly Launcher')
    elif os.name == 'nt':
        d = os.path.join(os.environ.get('APPDATA', os.path.expanduser('~')),
                         'HamClock WebAssembly Launcher')
    else:
        d = os.path.join(os.environ.get('XDG_CONFIG_HOME', os.path.expanduser('~/.config')),
                         'hamclock-wasm-launcher')
    return os.path.join(d, 'settings.json')


def valid_hostport(s):
    m = re.fullmatch(r'([A-Za-z0-9.-]+):(\d{1,5})', s.strip())
    return bool(m) and 0 < int(m.group(2)) < 65536


class Launcher:
    def __init__(self, root):
        self.root = root
        self.builds = find_builds()
        self.settings = self.load_settings()
        self.port = int(self.settings.get('port', 8000))
        self.proc = None
        self.state = 'stopped'          # stopped, starting, running, stopping
        self.tabs = 0                   # HamClock tabs connected to devserver.py
        self.lines = []                 # everything devserver.py printed, for redisplay and saving
        self.events = queue.Queue()     # from the reader thread
        self.url = ''
        self.hostport = ''
        self.quitting = False

        root.title(APP)
        root.minsize(640, 540)
        root.protocol('WM_DELETE_WINDOW', self.quit)
        self.build_menu()
        self.build_window()
        self.update_controls()
        self.say(f'{APP}. Choose a size and a backend, then Start HamClock.')
        if not self.builds:
            self.say('No HamClock builds found next to this launcher: expected folders such as '
                     '1600x960/ holding hamclock.wasm and devserver.py.', problem=True)
        if tk.TkVersion < 8.6:
            self.say(f'This Python has an old Tk ({tk.TkVersion}); the window may look odd. '
                     'Python from python.org is recommended.', problem=True)
        root.after(100, self.poll)

    # ---- settings -------------------------------------------------------------------------------

    def load_settings(self):
        try:
            with open(settings_path()) as f:
                return json.load(f)
        except (OSError, ValueError):
            return {}

    def save_settings(self):
        self.settings.update(size=self.size.get(), backend=self.backend.get(),
                             custom=self.custom_value(), show_requests=self.show_requests.get(),
                             port=self.port, rest_on=self.rest_on.get(),
                             rest_port=self.rest_port_value(), rest_lan=self.rest_lan.get(),
                             local_devices=self.devices, udp_lan=self.udp_lan.get(),
                             keep_awake=self.keep_awake.get())
        try:
            os.makedirs(os.path.dirname(settings_path()), exist_ok=True)
            with open(settings_path(), 'w') as f:
                json.dump(self.settings, f, indent=2)
        except OSError as e:
            self.say(f'Could not save settings: {e}', problem=True)

    # ---- window ---------------------------------------------------------------------------------

    def build_menu(self):
        bar = tk.Menu(self.root)

        # Edit: each item sends the same request as its keyboard shortcut to whichever part of the
        # window has focus, so it does exactly what the keys do. On macOS the menu takes the
        # Command keys; elsewhere the labels are only reminders and the keys work as before.
        mac = self.root.tk.call('tk', 'windowingsystem') == 'aqua'
        key = (lambda k: f'Command-{k}') if mac else (lambda k: f'Ctrl+{k}')
        editm = tk.Menu(bar, tearoff=False)
        editm.add_command(label='Cut', accelerator=key('X'), command=lambda: self.edit('<<Cut>>'))
        editm.add_command(label='Copy', accelerator=key('C'), command=lambda: self.edit('<<Copy>>'))
        editm.add_command(label='Paste', accelerator=key('V'), command=lambda: self.edit('<<Paste>>'))
        editm.add_separator()
        editm.add_command(label='Select All', accelerator=key('A'),
                          command=lambda: self.edit('<<SelectAll>>'))
        bar.add_cascade(label='Edit', menu=editm, underline=0)

        # HamClock: its own upload pages, as the other ports' settings link to them, and the RESTful
        # API they come through
        self.hcmenu = tk.Menu(bar, tearoff=False)
        for label, page in REST_PAGES:
            self.hcmenu.add_command(label=label, command=lambda page=page: self.open_rest_page(page))
        self.hcmenu.add_separator()
        self.hcmenu.add_command(label=REST_SETTINGS, command=self.rest_settings)
        self.hcmenu.add_command(label=LOCAL_DEVICES, command=self.local_devices)
        # the tab asks the browser to keep the screen on while it shows: on unless turned off
        self.hcmenu.add_separator()
        self.keep_awake = tk.BooleanVar(value=self.settings.get('keep_awake', True))
        self.hcmenu.add_checkbutton(label=KEEP_AWAKE, variable=self.keep_awake,
                                    command=self.toggle_keep_awake)
        bar.add_cascade(label='HamClock', menu=self.hcmenu, underline=0)

        helpm = tk.Menu(bar, tearoff=False)
        helpm.add_command(label='User Guide', command=self.open_user_guide)
        helpm.add_command(label='README on GitHub', command=lambda: webbrowser.open(README))
        helpm.add_command(label='Licenses', command=lambda: webbrowser.open(LICENSES))
        helpm.add_command(label='About ' + APP, command=self.about)
        bar.add_cascade(label='Help', menu=helpm, underline=0)
        self.root.config(menu=bar)

    def edit(self, request):
        """an Edit menu item: the box being typed in, such as Host:Port, otherwise the output"""
        w = self.root.focus_get()
        if w is self.text or not isinstance(w, (ttk.Entry, tk.Entry, tk.Text)):
            w = self.text
            if request in ('<<Cut>>', '<<Paste>>'):
                return                  # the output is read-only
            w.focus_set()
        w.event_generate(request)

    def build_window(self):
        main = ttk.Frame(self.root, padding=12)
        main.pack(fill='both', expand=True)
        main.columnconfigure(0, weight=1)

        # sizes
        sizes = ttk.LabelFrame(main, text='Select HamClock Version', padding=(10, 6))
        sizes.grid(row=0, column=0, sticky='ew')
        sizes.columnconfigure((0, 1), weight=1)
        first = next(iter(self.builds), SIZES[0])
        self.size = tk.StringVar(value=self.settings.get('size') if self.settings.get('size')
                                 in self.builds else first)
        self.size_buttons = []
        for i, s in enumerate(SIZES):
            b = ttk.Radiobutton(sizes, text=f'hamclock-wasm-{s}', value=s, variable=self.size)
            b.grid(row=i // 2, column=i % 2, sticky='w', pady=3)
            b.present = s in self.builds
            self.size_buttons.append(b)

        # backends
        backs = ttk.LabelFrame(main, text='Backend Server', padding=(10, 6))
        backs.grid(row=1, column=0, sticky='ew', pady=(10, 0))
        self.backend = tk.StringVar(value=self.settings.get('backend', 'ohb'))
        self.backend_buttons = []
        for i, (key, label, _) in enumerate(BACKENDS):
            b = ttk.Radiobutton(backs, text=label, value=key, variable=self.backend,
                                command=self.update_controls)
            b.grid(row=i, column=0, sticky='w', pady=3)
            self.backend_buttons.append(b)
        self.custom_label = ttk.Label(backs, text='Host:Port:')
        self.custom_label.grid(row=2, column=1, padx=(14, 4))
        self.custom = ttk.Entry(backs, width=34)
        self.custom.grid(row=2, column=2, sticky='w')
        self.custom.bind('<FocusIn>', self.hint_off)
        self.custom.bind('<FocusOut>', self.hint_on)
        if self.settings.get('custom'):
            self.custom.insert(0, self.settings['custom'])
        else:
            self.hint_on()

        # RESTful API: HamClock's own web server (the commands and pages other programs use, port
        # 8080 natively). A page can't listen on a port, so devserver.py takes it for HamClock. Its
        # settings are in a window from the HamClock menu, its address in the status line.
        self.rest_on = tk.BooleanVar(value=self.settings.get('rest_on', True))
        self.rest_port = tk.StringVar(value=str(self.settings.get('rest_port', 8080)))
        self.rest_lan = tk.BooleanVar(value=self.settings.get('rest_lan', False))
        self.rest_url = ''
        self.rest_open = False                  # listening for other computers too
        self.rest_note = (REST_IDLE, False)     # for the settings window: text, is it a problem
        self.rest_win = None
        # other devices on this computer or the local network the relay may reach (--tcp-allow)
        self.devices = [d for d in self.settings.get('local_devices', []) if valid_hostport(d)]
        # UDP spots (WSJT-X, JTDX, loggers) on a plain port: from this computer only, unless checked
        self.udp_lan = tk.BooleanVar(value=self.settings.get('udp_lan', False))
        self.dev_win = None

        # buttons
        btns = ttk.Frame(main)
        btns.grid(row=2, column=0, pady=12)
        self.start_btn = ttk.Button(btns, text='Start HamClock', command=self.start)
        self.stop_btn = ttk.Button(btns, text='Stop HamClock', command=self.stop)
        self.open_btn = ttk.Button(btns, text='Open in Browser', command=self.open_browser)
        self.clear_btn = ttk.Button(btns, text='Clear Output', command=self.clear)
        for i, b in enumerate((self.start_btn, self.stop_btn, self.open_btn, self.clear_btn)):
            b.grid(row=0, column=i, padx=4)

        self.status = ttk.Label(main, text='Status: Ready', anchor='w', justify='left')
        self.status.grid(row=3, column=0, sticky='ew')
        self.status.bind('<Configure>', lambda e: self.status.configure(wraplength=e.width))

        # output
        out = ttk.LabelFrame(main, text='HamClock Output', padding=(10, 6))
        out.grid(row=4, column=0, sticky='nsew', pady=(10, 0))
        main.rowconfigure(4, weight=1)
        out.columnconfigure(2, weight=1)
        out.rowconfigure(0, weight=1)
        self.text = ScrolledText(out, height=14, wrap='word', font='TkFixedFont',
                                 state='disabled', borderwidth=1, relief='solid')
        self.text.grid(row=0, column=0, columnspan=3, sticky='nsew')
        self.text.tag_configure('problem', foreground='#d32f2f')
        self.text.tag_configure('launcher', foreground='#1e88e5')
        self.show_requests = tk.BooleanVar(value=self.settings.get('show_requests', False))
        ttk.Checkbutton(out, text='Show file requests', variable=self.show_requests,
                        command=self.redisplay).grid(row=1, column=0, sticky='w', pady=(6, 0))
        self.hold = tk.BooleanVar(value=False)
        ttk.Checkbutton(out, text='Stop scrolling log', variable=self.hold,
                        command=self.follow).grid(row=1, column=1, sticky='w', padx=(14, 0), pady=(6, 0))
        ttk.Button(out, text='Save Output…', command=self.save_output).grid(
            row=1, column=2, sticky='e', pady=(6, 0))

    def hint_on(self, *_):
        if not self.custom.get():
            self.custom.insert(0, CUSTOM_HINT)
            self.custom.configure(foreground='gray')

    def hint_off(self, *_):
        if self.custom.get() == CUSTOM_HINT and str(self.custom.cget('foreground')) == 'gray':
            self.custom.delete(0, 'end')
            self.custom.configure(foreground='')

    def custom_value(self):
        v = self.custom.get().strip()
        return '' if v == CUSTOM_HINT and str(self.custom.cget('foreground')) == 'gray' else v

    def update_controls(self):
        idle = self.state == 'stopped'
        for b in self.size_buttons:
            b.state(['!disabled'] if idle and b.present else ['disabled'])
        for b in self.backend_buttons:
            b.state(['!disabled'] if idle else ['disabled'])
        custom_ok = idle and self.backend.get() == 'custom'
        self.custom.state(['!disabled'] if custom_ok else ['disabled'])
        self.custom_label.state(['!disabled'] if custom_ok else ['disabled'])
        self.start_btn.state(['!disabled'] if idle and self.builds else ['disabled'])
        self.stop_btn.state(['!disabled'] if self.state in ('starting', 'running') else ['disabled'])
        self.open_btn.state(['!disabled'] if self.state == 'running' else ['disabled'])
        for i in range(len(REST_PAGES)):
            self.hcmenu.entryconfigure(i, state='normal' if self.state == 'running' else 'disabled')
        w = self.rest_win
        if w:
            w.on_btn.state(['!disabled'] if idle else ['disabled'])
            rest_ok = idle and self.rest_on.get()
            w.port.state(['!disabled'] if rest_ok else ['disabled'])
            w.lan_btn.state(['!disabled'] if rest_ok else ['disabled'])
            w.copy.state(['!disabled'] if self.rest_url else ['disabled'])
            text, problem = self.rest_note
            w.note.configure(text=text, foreground='#d32f2f' if problem else 'gray')
            w.hint.configure(text='Changes take effect the next time HamClock starts.' if idle else
                             'Stop HamClock to change these.')
        w = self.dev_win
        if w:
            w.box.configure(state='normal' if idle else 'disabled',
                            foreground=w.box_fg if idle else 'gray')
            w.udp_btn.state(['!disabled'] if idle else ['disabled'])
            w.hint.configure(text='Changes take effect the next time HamClock starts.' if idle else
                             'Stop HamClock to change these.')

    def rest_port_value(self):
        try:
            return int(self.rest_port.get().strip())
        except ValueError:
            return 0

    def rest_settings(self):
        """HamClock > REST Server Settings: one small window, brought to the front if already open"""
        if self.rest_win:
            self.rest_win.deiconify()
            self.rest_win.lift()
            self.rest_win.focus_set()
            return
        w = self.rest_win = tk.Toplevel(self.root)
        w.withdraw()                    # placed over the launcher's middle before it shows
        w.title('REST Server Settings')
        w.transient(self.root)
        w.resizable(False, False)
        f = ttk.Frame(w, padding=14)
        f.pack(fill='both', expand=True)
        f.columnconfigure(2, weight=1)
        ttk.Label(f, wraplength=460, justify='left', text=
                  "HamClock's RESTful API: the commands and pages scripts and other programs use, "
                  "as on HamClock's other ports. It answers while the HamClock tab is open.").grid(
                  row=0, column=0, columnspan=3, sticky='w', pady=(0, 10))
        w.on_btn = ttk.Checkbutton(f, text='On, port', variable=self.rest_on,
                                   command=self.update_controls)
        w.on_btn.grid(row=1, column=0, sticky='w')
        w.port = ttk.Entry(f, width=6, textvariable=self.rest_port)
        w.port.grid(row=1, column=1, sticky='w', padx=(4, 0))
        w.lan_btn = ttk.Checkbutton(f, text='Allow other computers on my network',
                                    variable=self.rest_lan)
        w.lan_btn.grid(row=2, column=0, columnspan=3, sticky='w', pady=(6, 0))
        w.note = ttk.Label(f, anchor='w', justify='left', wraplength=340)
        w.note.grid(row=3, column=0, columnspan=3, sticky='w', pady=(10, 0))
        w.copy = ttk.Button(f, text='Copy address', command=self.copy_rest_address)
        w.copy.grid(row=3, column=2, sticky='e', pady=(10, 0))
        w.hint = ttk.Label(f, anchor='w', foreground='gray')
        w.hint.grid(row=4, column=0, columnspan=3, sticky='w', pady=(10, 0))
        ttk.Button(f, text='Close', command=self.close_rest_settings).grid(
            row=5, column=2, sticky='e', pady=(12, 0))
        w.protocol('WM_DELETE_WINDOW', self.close_rest_settings)
        w.bind('<Escape>', lambda e: self.close_rest_settings())
        self.update_controls()
        self.show_centred(w)

    def show_centred(self, w):
        """show a window built withdrawn, over the middle of the launcher and on screen"""
        w.update_idletasks()
        r = self.root
        x = r.winfo_rootx() + (r.winfo_width() - w.winfo_reqwidth()) // 2
        y = r.winfo_rooty() + (r.winfo_height() - w.winfo_reqheight()) // 2
        x = max(0, min(x, r.winfo_screenwidth() - w.winfo_reqwidth()))
        y = max(0, min(y, r.winfo_screenheight() - w.winfo_reqheight()))
        w.geometry(f'+{x}+{y}')
        w.deiconify()
        w.focus_set()

    def local_devices(self):
        """HamClock > Local Devices: host:port entries the relay may reach on this computer or the
        local network beyond the usual rigctld, rotctld, flrig and gpsd ports; --tcp-allow"""
        if self.dev_win:
            self.dev_win.deiconify()
            self.dev_win.lift()
            self.dev_win.focus_set()
            return
        w = self.dev_win = tk.Toplevel(self.root)
        w.withdraw()
        w.title('Local Devices')
        w.transient(self.root)
        w.resizable(False, False)
        f = ttk.Frame(w, padding=14)
        f.pack(fill='both', expand=True)
        f.columnconfigure(0, weight=1)
        ttk.Label(f, wraplength=460, justify='left', text=LOCAL_INTRO).grid(
            row=0, column=0, columnspan=2, sticky='w', pady=(0, 10))
        w.box = tk.Text(f, width=40, height=5, wrap='none', font='TkFixedFont', undo=True,
                        borderwidth=1, relief='solid')
        w.box.grid(row=1, column=0, columnspan=2, sticky='w')
        w.box.insert('1.0', '\n'.join(self.devices))
        w.box_fg = w.box.cget('foreground')     # the system's, which follows dark mode
        ttk.Label(f, foreground='gray', text='For example:  shack-pi.local:4532   or   '
                  '192.168.1.20:7300').grid(row=2, column=0, columnspan=2, sticky='w', pady=(4, 0))
        w.udp_btn = ttk.Checkbutton(f, text='Accept UDP spots from other computers', variable=self.udp_lan)
        w.udp_btn.grid(row=3, column=0, columnspan=2, sticky='w', pady=(12, 0))
        ttk.Label(f, foreground='gray', wraplength=460, justify='left', text=
                  "For the DX Cluster pane's UDP spots from WSJT-X, JTDX or a logger (Setup: Cluster? Yes, "
                  'UDP? Yes) on a port: off, only from this computer. A multicast group is always '
                  'joined for your whole network.').grid(row=4, column=0, columnspan=2, sticky='w', pady=(2, 0))
        w.hint = ttk.Label(f, anchor='w', foreground='gray')
        w.hint.grid(row=5, column=0, sticky='w', pady=(10, 0))
        ttk.Button(f, text='Close', command=self.close_local_devices).grid(
            row=6, column=1, sticky='e', pady=(12, 0))
        w.protocol('WM_DELETE_WINDOW', self.close_local_devices)
        w.bind('<Escape>', lambda e: self.close_local_devices())
        self.update_controls()
        self.show_centred(w)
        w.box.focus_set()

    def close_local_devices(self):
        w = self.dev_win
        if not w:
            return
        if self.state == 'stopped':
            entries = [e for e in re.split(r'[\s,]+', w.box.get('1.0', 'end')) if e]
            bad = [e for e in entries if not valid_hostport(e)]
            if bad:
                messagebox.showerror(APP, 'Enter each device as host:port, for example '
                                     'shack-pi.local:4532. Not understood: ' + ', '.join(bad),
                                     parent=w)
                return
            self.devices = list(dict.fromkeys(e.lower() for e in entries))
        w.destroy()
        self.dev_win = None
        self.save_settings()

    def close_rest_settings(self):
        if self.rest_win:
            self.rest_win.destroy()
            self.rest_win = None
            self.save_settings()

    # show one of HamClock's pages in the HamClock tab's overlay: devserver.py passes the request on,
    # and says if no tab is open, when handle_line() opens one that shows it once HamClock runs
    def open_rest_page(self, page):
        if not (self.proc and self.state == 'running'):
            return
        if not self.rest_url:
            if self.rest_on.get() and self.rest_note[1]:    # on, but it couldn't start
                why, fix = self.rest_note[0], 'Choose another port'
            else:
                why, fix = 'The REST server is off.', 'Turn it on'
            messagebox.showinfo(APP, f'{why}\n\nHamClock\'s pages come through its REST server. {fix} '
                                'in HamClock > REST Server Settings, then stop and start HamClock.',
                                parent=self.root)
            return
        try:
            self.proc.stdin.write(f'open {page}\n')
            self.proc.stdin.flush()
        except OSError:
            pass

    def toggle_keep_awake(self):
        """HamClock > Keep Screen On: saved, and passed on at once if HamClock is running"""
        self.save_settings()
        if self.proc and self.state in ('starting', 'running'):
            try:
                self.proc.stdin.write(f"awake {'on' if self.keep_awake.get() else 'off'}\n")
                self.proc.stdin.flush()
            except OSError:
                pass

    def copy_rest_address(self):
        if self.rest_url:
            self.root.clipboard_clear()
            self.root.clipboard_append(self.rest_url)
            self.say(f'Copied {self.rest_url}')

    def show_rest(self, text, problem=False):
        self.rest_note = (text, problem)
        self.update_controls()
        if self.state == 'running':
            self.running_status()

    def set_status(self, s):
        self.status.configure(text='Status: ' + s)

    def running_status(self):
        tabs = (f'{self.tabs} browser tab open' if self.tabs == 1 else
                f'{self.tabs} browser tabs open' if self.tabs else 'no browser tab open')
        rest = (f'REST at {self.rest_url}' + (' (open to your network)' if self.rest_open else '')
                if self.rest_url else 'REST off')
        self.set_status(f'Running {self.size.get()} at http://localhost:{self.port}/, {rest}, '
                        f'backend {self.hostport}; {tabs}')

    # ---- output ---------------------------------------------------------------------------------

    def say(self, msg, problem=False):
        """a message from the launcher itself"""
        self.add_line(('!! ' if problem else '-- ') + msg)

    def add_line(self, line):
        self.lines.append(line)
        if len(self.lines) > 20000:
            del self.lines[:5000]
        self.show_line(line)

    def show_line(self, line):
        if not self.show_requests.get() and ACCESS_LINE.match(line):
            return
        tag = ('problem' if line.startswith('!! ') or (not line.startswith('HC: ') and
                                                      PROBLEM_LINE.search(line))
               else 'launcher' if line.startswith('-- ') else ())
        self.text.configure(state='normal')
        self.text.insert('end', line + '\n', tag)
        self.text.configure(state='disabled')
        self.follow()

    def follow(self):
        """show the newest output, unless Stop scrolling log is checked"""
        if not self.hold.get():
            self.text.see('end')

    def redisplay(self):
        self.text.configure(state='normal')
        self.text.delete('1.0', 'end')
        self.text.configure(state='disabled')
        for line in self.lines[-5000:]:
            self.show_line(line)
        self.text.see('end')
        self.save_settings()

    def clear(self):
        self.lines.clear()
        self.redisplay()

    def save_output(self):
        fn = filedialog.asksaveasfilename(parent=self.root, title='Save HamClock Output',
                                          defaultextension='.txt',
                                          initialfile=time.strftime('hamclock-output-%Y%m%d-%H%M.txt'))
        if fn:
            try:
                with open(fn, 'w', encoding='utf-8') as f:
                    f.write('\n'.join(self.lines) + '\n')
            except OSError as e:
                messagebox.showerror(APP, f'Could not save: {e}', parent=self.root)

    # ---- devserver.py ---------------------------------------------------------------------------

    def start(self):
        if self.state != 'stopped' or not self.builds:
            return
        key = self.backend.get()
        hostport = next(hp for k, _, hp in BACKENDS if k == key) or self.custom_value()
        if not valid_hostport(hostport):
            messagebox.showerror(APP, 'Enter the custom backend as host:port, for example '
                                 'myserver.example.com:80', parent=self.root)
            return
        rest_port = self.rest_port_value()
        if self.rest_on.get() and not (0 < rest_port < 65536 and rest_port != self.port):
            messagebox.showerror(APP, 'In HamClock > REST Server Settings, enter a port from 1 to '
                                 f'65535, other than {self.port}, for example 8080', parent=self.root)
            self.rest_settings()
            return
        self.hostport = hostport.strip()
        self.save_settings()
        folder = self.builds[self.size.get()]
        # in the Windows app sys.executable is this launcher, not Python: main() runs devserver.py
        cmd = [sys.executable, '--devserver' if FROZEN else '-u',
               os.path.join(folder, 'devserver.py'), '--port', str(self.port),
               '--backend-url', 'http://' + self.hostport,
               '--show-hamclock-log', '--exit-on-stdin-close', '--launcher',
               '--rest-port', str(rest_port if self.rest_on.get() else 0)]
        if self.rest_on.get() and self.rest_lan.get():
            cmd += ['--rest-bind', '0.0.0.0']
        for d in self.devices:
            cmd += ['--tcp-allow', d]
        if self.udp_lan.get():
            cmd += ['--udp-lan']
        if self.keep_awake.get():
            cmd += ['--keep-screen-on']
        env = dict(os.environ, PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1')
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        self.say(f'Starting HamClock {self.size.get()} with backend {self.hostport}')
        try:
            self.proc = subprocess.Popen(cmd, cwd=folder, env=env, creationflags=flags,
                                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                         stderr=subprocess.STDOUT, text=True, encoding='utf-8',
                                         errors='replace', bufsize=1)
        except OSError as e:
            self.say(f'Could not run devserver.py: {e}', problem=True)
            return
        if not self.rest_on.get():
            self.show_rest('Off')
        self.url = f'http://localhost:{self.port}/?b={self.hostport}'
        self.tabs = 0
        self.state = 'starting'
        self.set_status('Starting…')
        self.update_controls()
        threading.Thread(target=self.read_output, args=(self.proc,), daemon=True).start()

    def read_output(self, proc):
        for line in proc.stdout:
            self.events.put(('line', line.rstrip('\r\n')))
        self.events.put(('exit', proc.wait()))

    def poll(self):
        try:
            while True:
                kind, value = self.events.get_nowait()
                if kind == 'line':
                    self.handle_line(value)
                else:
                    self.server_exited(value)
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

    def handle_line(self, line):
        if not line and self.state != 'running':
            return
        self.add_line(line)
        m = OPEN_NO_TAB.match(line)
        if m and self.url:
            webbrowser.open(f'{self.url}&open={m.group(1)}')
        m = REST_ON_LINE.match(line)
        if m:
            self.rest_url = m.group(1)
            self.rest_open = m.group(2).startswith('0.0.0.0')
            where = ('other computers use this computer\'s address with the same port'
                     if m.group(2).startswith('0.0.0.0') else 'this computer only')
            self.show_rest(f'{self.rest_url}  ({where}; answers while the HamClock tab is open)')
        m = REST_OFF_LINE.match(line)
        if m:
            self.rest_url = ''
            self.show_rest('Off: ' + m.group(1), problem=True)
        if line.startswith('HamClock: http://localhost') and self.state == 'starting':
            self.state = 'running'
            self.running_status()
            self.update_controls()
            # a tab left open from before reconnects by itself within a couple of seconds; only
            # open a new one if none does
            self.root.after(2500, self.open_if_no_tab)
        m = PAGE_LINE.match(line)
        if m:
            self.tabs = int(m.group(1))
            if self.state == 'running':
                self.running_status()

    def open_if_no_tab(self):
        if self.state == 'running' and not self.tabs:
            self.open_browser()

    def open_browser(self):
        if self.state == 'running':
            webbrowser.open(self.url)

    def stop(self):
        """stop devserver.py by closing its input, so it tells the HamClock tab first"""
        if not self.proc or self.state not in ('starting', 'running'):
            return
        self.state = 'stopping'
        self.set_status('Stopping…')
        self.update_controls()
        try:
            self.proc.stdin.close()
        except OSError:
            pass
        # it should be gone within a second; if not, insist
        proc = self.proc
        self.root.after(3000, lambda: proc.poll() is None and proc.terminate())
        self.root.after(5000, lambda: proc.poll() is None and proc.kill())

    def server_exited(self, code):
        was = self.state
        self.proc = None
        self.state = 'stopped'
        self.tabs = 0
        self.rest_url = ''
        self.show_rest(REST_IDLE)
        if was == 'starting':
            self.set_status('Could not start HamClock; see the output below')
            self.say(f'devserver.py exited ({code}) before it was ready', problem=True)
        elif was == 'running':
            self.set_status('HamClock stopped unexpectedly; see the output below')
            self.say(f'devserver.py exited unexpectedly ({code})', problem=True)
        else:
            self.set_status('Stopped. The HamClock tab says so: close it, or Start HamClock again')
            self.say('Stopped')
        if self.quitting:
            self.root.destroy()

    def quit(self):
        if self.state in ('starting', 'running', 'stopping'):
            if not messagebox.askyesno(APP, 'HamClock is running. Stop it and quit?',
                                       parent=self.root):
                return
            self.quitting = True
            if self.state != 'stopping':
                self.stop()
            return                  # server_exited() closes the window
        self.save_settings()
        self.root.destroy()

    def open_user_guide(self):
        """the user guide next to the launcher (the release zip has it), or rendered in a source
        checkout, else the latest release, which has it as a download of its own"""
        for path in (os.path.join(HERE, 'user-guide.pdf'), os.path.join(HERE, 'docs', 'user-guide.pdf')):
            if os.path.isfile(path):
                webbrowser.open(pathlib.Path(path).as_uri())
                return
        self.say('No user-guide.pdf next to the launcher; opening the latest release, which has it.')
        webbrowser.open(LATEST_RELEASE)

    def about(self):
        version = ''
        try:
            with open(os.path.join(HERE, 'VERSION')) as f:
                version = ' ' + f.read().strip()
        except OSError:
            pass
        messagebox.showinfo(f'About {APP}', f'{APP}{version}\n\n'
            'Runs HamClock, compiled to WebAssembly, in your web browser, with devserver.py on '
            'this computer to reach the backend, hams.at, Meshtastic, DX clusters, HamAlert and '
            'APRS-IS.\n\n'
            'HamClock was created by Elwood Downey, WB0OEW, who became a Silent Key in January '
            '2026. It lives on as openhamclock, with the Open HamClock Backend.\n\n'
            f'{REPO}', parent=self.root)


def main():
    if FROZEN and sys.argv[1:2] == ['--devserver']:
        sys.argv = sys.argv[2:]
        runpy.run_path(sys.argv[0], run_name='__main__')
        return
    root = tk.Tk()
    Launcher(root)
    root.mainloop()


if __name__ == '__main__':
    main()
