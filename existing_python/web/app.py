from flask import Flask, render_template, request, jsonify
from flask_socketio import SocketIO
from datetime import timedelta
from keyboard import Key, Mouse, send_key, send_keys
import json
import os
import time
import threading

app = Flask(__name__)
app.config["SEND_FILE_MAX_AGE_DEFAULT"] = timedelta(days=30)

socketio = SocketIO(app, cors_allowed_origins="*", async_mode="threading")

@app.route("/")
def index():
    return render_template("index.html")

############ GOW3 ########################################

# --- USB HID Keycode Mappings ---
# Adjust these scancodes to match your emulator (e.g., RPCS3) keyboard configuration:

KEY_REGISTRY = {
    'R1': Key.KEY_E,
    'CROSS': Key.KEY_SPACE,
    'CIRCLE': Key.KEY_LEFTSHIFT,
    'SQUARE': Mouse.LEFT,
    'TRIANGLE': Mouse.RIGHT,
    'NONE': 0x00
}

KEY_NAMES = {}

for id in KEY_REGISTRY:
    if id == 'NONE':
        continue
    KEY_NAMES[KEY_REGISTRY[id]] = id

# Threading control
harp_thread = None
stop_event = threading.Event()
manual_input_event = threading.Event()
manual_state_lock = threading.Lock()
manual_expected_index = None

def load_harp_sequence():
    """Reads the JSON file dynamically every time it's called."""
    path = 'templates/gow3/harp_sequence.json'
    if not os.path.exists(path):
        return []
        
    with open(path, 'r') as f:
        data = json.load(f)
        
    sequence = []
    for item in data:
        k1 = KEY_REGISTRY.get(item['key1'].upper(), 0x00)
        k2 = KEY_REGISTRY.get(item['key2'].upper(), 0x00)
        delay = float(item['delay'])
        sequence.append((k1, k2, delay))
    return sequence

def get_key_name(k1, k2):
    name1 = KEY_NAMES.get(k1, f"0x{k1:02X}")
    if k2 != 0x00:
        name2 = KEY_NAMES.get(k2, f"0x{k2:02X}")
        return f"{name1} + {name2}"
    return name1

def run_harp_puzzle(socketio_instance, manual=False):
    global manual_expected_index
    stop_event.clear()
    manual_input_event.clear()
    with manual_state_lock:
        manual_expected_index = None
    
    # Load sequence from file dynamically on play
    harp_sequence = load_harp_sequence()
    if not harp_sequence:
        socketio_instance.emit('gow3: status', {'status': 'error', 'message': 'harp_sequence.json not found or empty!'})
        return

    socketio_instance.emit('gow3: status', {'status': 'running', 'message': 'Starting harp sequence...'})
    
    for idx, (k1, k2, delay) in enumerate(harp_sequence, 1):
        if stop_event.is_set():
            socketio_instance.emit('gow3: status', {'status': 'stopped', 'message': 'Sequence stopped by user.'})
            break
            
        key_desc = get_key_name(k1, k2)

        if manual:
            with manual_state_lock:
                manual_expected_index = idx
        
        socketio_instance.emit('gow3: update', {
            'index': idx, 
            'total': len(harp_sequence), 
            'key': key_desc,
            'manual': manual
        })

        if manual:
            while not stop_event.is_set():
                if manual_input_event.wait(timeout=0.1):
                    manual_input_event.clear()
                    break
            if stop_event.is_set():
                socketio_instance.emit('gow3: status', {'status': 'stopped', 'message': 'Sequence stopped by user.'})
                break
        
        if k2 != 0x00:
            send_keys(k1, key2=k2, release=True)
        else:
            send_key(k1, release=True)
            
        if not manual:
            time.sleep(delay)
    else:
        socketio_instance.emit('gow3: status', {'status': 'completed', 'message': 'Sequence completed successfully!'})

@app.route("/gow3")
def gow3_index():
    return render_template("gow3/index.html")

@socketio.on("gow3: playharp")
def handle_playharp(data):
    global harp_thread
    # Prevent starting a new thread if one is already running
    if harp_thread is None or not harp_thread.is_alive():
        manual = data.get("mode") == "manual"
        harp_thread = threading.Thread(target=run_harp_puzzle, args=(socketio, manual))
        harp_thread.start()

@socketio.on("gow3: pressharp")
def handle_manual_press(data):
    global manual_expected_index
    try:
        index = int(data.get("index"))
    except (TypeError, ValueError):
        return

    with manual_state_lock:
        if manual_expected_index != index:
            return
        manual_expected_index = None
        manual_input_event.set()

@socketio.on("gow3: stopharp")
def handle_stopharp(data):
    global manual_expected_index
    stop_event.set() 
    manual_input_event.set()
    with manual_state_lock:
        manual_expected_index = None

##########################################################

############ HOGWARTS LEGACY #############################

SpellSetKey = {
    "1": Key.KEY_F1,
    "2": Key.KEY_F2,
    "3": Key.KEY_F3,
    "4": Key.KEY_F4,
}

SlotKey = {
    "1": Key.KEY_1,
    "2": Key.KEY_2,
    "3": Key.KEY_3,
    "4": Key.KEY_4,
}

def load_hlspell_data():
    with open("templates/hogwarts-legacy/spells.json", "r") as f:
        return json.load(f)

def save_hlspell_data(data):
    with open("templates/hogwarts-legacy/spells.json", "w") as f:
        json.dump(data, f, indent=4, sort_keys=False)

@app.route("/hogwarts-legacy")
def hl_index():
    data = load_hlspell_data()
    return render_template(
        "hogwarts-legacy/index.html",
        all_spells=data["all_spells"],
        spell_sets=data["spell_sets"]
    )

@app.route("/hogwarts-legacy/edit")
def hl_edit():
    data = load_hlspell_data() 
    return render_template(
        "hogwarts-legacy/edit.html",
        all_spells=data["all_spells"],
        spell_sets=data["spell_sets"],
        spell_order=data.get("spell_order", list(data["all_spells"].keys()))
    )



@app.route("/hogwarts-legacy/save-layout", methods=["POST"])
def hl_save_layout():
    data = request.get_json()
    # Preserve order using spell_order from client
    save_hlspell_data(data)
    return "ok"


@socketio.on("hogwarts-legacy: cast")
def hl_handle_cast(data):
    spellset = data.get("spellset")
    slot = data.get("slot")

    game = load_hlspell_data()
    spell_sets = game["spell_sets"]

    if spellset not in spell_sets:
        return
    if slot not in spell_sets[spellset]:
        return

    send_key(SpellSetKey[spellset])
    time.sleep(0.04)
    send_key(SlotKey[slot])

##########################################################

if __name__ == "__main__":
    socketio.run(app, host="0.0.0.0", port=5000, debug=True)

