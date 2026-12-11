import time
import tkinter as tk
from pynput.keyboard import Controller, Key, Listener

# --- Configuration ---
TARGET_WPM = 100                        # Fixed typing speed (5 chars = 1 word)
START_DELAY = 9.0                      # Seconds after pressing Enter to focus your code editor
EDITOR_SPLITS_BRACES_ON_ENTER = True   # True for VS Code, Monaco, CodeMirror, LeetCode, etc.
DISMISS_AUTOCOMPLETE = False           # Set True if editor autocomplete popups swallow Enter

CHAR_INTERVAL = 12.0 / TARGET_WPM      # Seconds per keystroke: 60 / (WPM * 5)
OPEN_BRACKETS = {"(", "[", "{"}
CLOSE_BRACKETS = {")": "(", "]": "[", "}": "{"}

keyboard = Controller()
abort_typing = False


def on_press(key):
    global abort_typing
    if key == Key.esc:
        abort_typing = True
        return False  # Stop listener


def get_clipboard_text() -> str:
    root = tk.Tk()
    root.withdraw()
    try:
        text = root.clipboard_get()
    except tk.TclError:
        text = ""
    finally:
        root.destroy()
    return text


def main():
    global abort_typing

    input("1. Copy your code (Ctrl+C), then press Enter here to start...")
    code = get_clipboard_text().replace("\r\n", "\n").replace("\r", "\n").rstrip("\n")

    if not code:
        print("Clipboard is empty.")
        return

    line_count = code.count("\n") + 1
    print(f"Loaded {len(code)} chars ({line_count} lines).")
    print(f"Focus your code editor within {START_DELAY:.0f} seconds... (Press ESC anytime to abort)")
    time.sleep(START_DELAY)

    abort_typing = False
    listener = Listener(on_press=on_press)
    listener.start()

    bracket_stack = []  # List of [open_char, is_multiline]
    at_line_start = True
    keystrokes_sent = 0

    start_time = time.perf_counter()
    next_deadline = start_time

    def send_action(action):
        nonlocal keystrokes_sent, next_deadline
        if isinstance(action, Key):
            keyboard.tap(action)
        else:
            keyboard.type(action)

        keystrokes_sent += 1
        next_deadline += CHAR_INTERVAL

        now = time.perf_counter()
        if now > next_deadline:
            next_deadline = now + CHAR_INTERVAL
        while time.perf_counter() < next_deadline:
            if abort_typing:
                return
            time.sleep(0.001)

    i = 0
    n = len(code)

    while i < n and not abort_typing:
        c = code[i]

        # 1. Strip leading spaces/tabs on new lines (let the editor auto-indent)
        if at_line_start and c in (" ", "\t"):
            i += 1
            continue

        # 2. Handle newlines
        if c == "\n":
            next_idx = i + 1
            while next_idx < n and code[next_idx] in (" ", "\t"):
                next_idx += 1

            # Step onto and past the editor's auto-created closing bracket line
            if (
                EDITOR_SPLITS_BRACES_ON_ENTER
                and next_idx < n
                and code[next_idx] in CLOSE_BRACKETS
                and bracket_stack
                and bracket_stack[-1][0] == CLOSE_BRACKETS[code[next_idx]]
                and bracket_stack[-1][1]
            ):
                bracket_stack.pop()
                send_action(Key.down)
                send_action(Key.end)
                at_line_start = False
                i = next_idx + 1
                continue

            # Mark top bracket as multiline if Enter follows immediately after opening it
            if bracket_stack and not at_line_start:
                prev_idx = i - 1
                while prev_idx >= 0 and code[prev_idx] in (" ", "\t"):
                    prev_idx -= 1
                if prev_idx >= 0 and code[prev_idx] == bracket_stack[-1][0]:
                    bracket_stack[-1][1] = True

            if DISMISS_AUTOCOMPLETE:
                keyboard.tap(Key.esc)

            send_action(Key.enter)
            at_line_start = True
            i += 1
            continue

        at_line_start = False

        # 3. Opening bracket: type it (editor auto-closes) and push onto stack
        if c in OPEN_BRACKETS:
            bracket_stack.append([c, False])
            send_action(c)
            i += 1
            continue

        # 4. Closing bracket: navigate past the editor's auto-inserted closing bracket
        if c in CLOSE_BRACKETS:
            if bracket_stack and bracket_stack[-1][0] == CLOSE_BRACKETS[c]:
                _, is_multiline = bracket_stack.pop()
                if EDITOR_SPLITS_BRACES_ON_ENTER and is_multiline:
                    send_action(Key.down)
                    send_action(Key.end)
                else:
                    send_action(Key.right)
            else:
                send_action(c)
            i += 1
            continue

        # 5. Regular character
        send_action(c)
        i += 1

    listener.stop()

    elapsed = time.perf_counter() - start_time
    actual_wpm = (keystrokes_sent * 12.0) / elapsed if elapsed > 0 else 0

    if abort_typing:
        print("\nAborted via ESC.")
    else:
        print(f"\nDone. Sent {keystrokes_sent} keystrokes at {actual_wpm:.1f} WPM.")


if __name__ == "__main__":
    main()