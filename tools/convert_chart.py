import os
import re
import sys
import struct
import shutil
import argparse
import subprocess


def parse_chart_section(text, resolution, timed_bpms, section_name, max_notes=2048, shift_ms=0):
    def tick_to_ms(target_tick):
        base_tick, base_ms, bpm = timed_bpms[0]
        for t, ms, b in timed_bpms:
            if t <= target_tick:
                base_tick, base_ms, bpm = t, ms, b
            else:
                break
        ms_per_tick = 60000.0 / (bpm * resolution)
        return int(round(base_ms + (target_tick - base_tick) * ms_per_tick))

    m = re.search(r"\[" + re.escape(section_name) + r"\]\s*\{(.*?)\}", text, re.S)
    if not m:
        return None

    notes_block = m.group(1)
    notes_map = {}
    dropped_neg = 0
    for line in notes_block.splitlines():
        nm = re.match(r"\s*(\d+)\s*=\s*N\s+(\d+)\s+(\d+)", line)
        if nm:
            tick = int(nm.group(1))
            lane = int(nm.group(2))
            sustain_ticks = int(nm.group(3))
            if lane > 4:
                continue  # Skip force/tap/open modifiers
            if lane == 4:
                lane = 3  # Map 5th (orange) lane to 4th lane
            ms = tick_to_ms(tick) + shift_ms
            if ms < 0:
                dropped_neg += 1
                continue
            if sustain_ticks > 0:
                duration_ms = max(0, (tick_to_ms(tick + sustain_ticks) + shift_ms) - ms)
            else:
                duration_ms = 0
            key = (ms, lane)
            if key not in notes_map or duration_ms > notes_map[key]:
                notes_map[key] = duration_ms

    if dropped_neg > 0:
        print(f"Info: [{section_name}] dropped {dropped_neg} note(s) with time < 0 ms after shift ({shift_ms} ms).")

    notes = [(ms, lane, dur) for (ms, lane), dur in notes_map.items()]
    notes.sort(key=lambda x: (x[0], x[1]))
    if len(notes) > max_notes:
        print(f"Warning: [{section_name}] notes ({len(notes)}) exceeds {max_notes}, truncating.")
        notes = notes[:max_notes]
    return notes


def parse_all_difficulties(chart_path, max_notes=2048, shift_ms=0):
    with open(chart_path, "r", encoding="utf-8-sig", errors="ignore") as f:
        text = f.read()

    res_match = re.search(r"Resolution\s*=\s*(\d+)", text)
    resolution = int(res_match.group(1)) if res_match else 192

    sync_block = re.search(r"\[SyncTrack\]\s*\{(.*?)\}", text, re.S)
    bpm_events = []
    if sync_block:
        for line in sync_block.group(1).splitlines():
            m = re.match(r"\s*(\d+)\s*=\s*B\s+(\d+)", line)
            if m:
                tick = int(m.group(1))
                bpm = int(m.group(2)) / 1000.0
                bpm_events.append((tick, bpm))
    if not bpm_events:
        bpm_events = [(0, 120.0)]
    bpm_events.sort(key=lambda x: x[0])

    timed_bpms = []
    current_ms = 0.0
    last_tick = 0
    last_bpm = bpm_events[0][1]
    for tick, bpm in bpm_events:
        if tick > last_tick:
            ms_per_tick = 60000.0 / (last_bpm * resolution)
            current_ms += (tick - last_tick) * ms_per_tick
        timed_bpms.append((tick, current_ms, bpm))
        last_tick = tick
        last_bpm = bpm

    sections = [
        ("EasySingle", "Easy"),
        ("MediumSingle", "Medium"),
        ("HardSingle", "Hard"),
        ("ExpertSingle", "Expert"),
    ]
    result = []
    for chart_sec, out_sec in sections:
        notes = parse_chart_section(text, resolution, timed_bpms, chart_sec, max_notes=max_notes, shift_ms=shift_ms)
        if notes:
            print(f"Section [{out_sec}] ({chart_sec}): {len(notes)} notes")
            result.append((out_sec, notes))

    if not result:
        raise RuntimeError("No guitar track (*Single) found in notes.chart!")
    return result


def _read_midi_tracks_and_tempos(midi_path):
    with open(midi_path, "rb") as f:
        raw = f.read()

    if len(raw) < 14 or raw[0:4] != b"MThd":
        raise ValueError(f"Invalid MIDI header in {midi_path}")

    hdr_len = struct.unpack(">I", raw[4:8])[0]
    _fmt, num_tracks, division = struct.unpack(">HHH", raw[8:14])
    if division == 0 or (division & 0x8000):
        raise ValueError(f"Unsupported MIDI time division: {division}")

    pos = 8 + hdr_len
    tempo_events = []
    tracks = []

    for _ in range(num_tracks):
        if pos + 8 > len(raw):
            break
        chunk_id = raw[pos:pos + 4]
        chunk_len = struct.unpack(">I", raw[pos + 4:pos + 8])[0]
        pos += 8
        track_end = min(len(raw), pos + chunk_len)

        if chunk_id != b"MTrk":
            pos = track_end
            continue

        abs_tick = 0
        running_status = 0
        tpos = pos
        track_name = ""
        active_notes = {}
        note_spans = []

        while tpos < track_end:
            delta, tpos = read_vlq(raw, tpos)
            abs_tick += delta
            if tpos >= track_end:
                break

            b = raw[tpos]
            if b == 0xFF:
                running_status = 0
                tpos += 1
                if tpos >= track_end:
                    break
                meta_type = raw[tpos]
                tpos += 1
                mlen, tpos = read_vlq(raw, tpos)
                mdata = raw[tpos:tpos + mlen]
                tpos += mlen
                if meta_type == 0x2F:
                    break
                if meta_type == 0x03 and not track_name:
                    track_name = mdata.decode("latin1", errors="ignore").strip()
                elif meta_type == 0x51 and len(mdata) == 3:
                    us_per_qn = (mdata[0] << 16) | (mdata[1] << 8) | mdata[2]
                    if us_per_qn > 0:
                        tempo_events.append((abs_tick, us_per_qn))
            elif b in (0xF0, 0xF7):
                running_status = 0
                tpos += 1
                slen, tpos = read_vlq(raw, tpos)
                tpos += slen
            else:
                if b & 0x80:
                    status = b
                    tpos += 1
                    if status < 0xF0:
                        running_status = status
                else:
                    if running_status == 0:
                        break
                    status = running_status

                msg_type = status & 0xF0
                ch = status & 0x0F
                if msg_type in (0xC0, 0xD0):
                    tpos += 1
                elif msg_type in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
                    if tpos + 1 >= track_end:
                        break
                    d1 = raw[tpos]
                    d2 = raw[tpos + 1]
                    tpos += 2
                    if msg_type == 0x90 and d2 > 0:
                        if (ch, d1) not in active_notes:
                            active_notes[(ch, d1)] = abs_tick
                    elif msg_type == 0x80 or (msg_type == 0x90 and d2 == 0):
                        start_tick = active_notes.pop((ch, d1), None)
                        if start_tick is not None:
                            note_spans.append((start_tick, abs_tick, d1))

        tracks.append((track_name, note_spans))
        pos = track_end

    return division, tempo_events, tracks


def parse_midi_difficulties(midi_path, max_notes=1024, shift_ms=0):
    division, tempo_events, tracks = _read_midi_tracks_and_tempos(midi_path)

    if not tempo_events:
        tempo_events = [(0, 500000)]
    tempo_events.sort(key=lambda x: x[0])

    timed_tempos = []
    current_ms = 0.0
    last_tick = 0
    last_us = tempo_events[0][1]
    for tick, us_per_qn in tempo_events:
        if tick > last_tick:
            ms_per_tick = (last_us / 1000.0) / division
            current_ms += (tick - last_tick) * ms_per_tick
        timed_tempos.append((tick, current_ms, us_per_qn))
        last_tick = tick
        last_us = us_per_qn

    def tick_to_ms(target_tick):
        base_tick, base_ms, us_per_qn = timed_tempos[0]
        for t, ms, us in timed_tempos:
            if t <= target_tick:
                base_tick, base_ms, us_per_qn = t, ms, us
            else:
                break
        ms_per_tick = (us_per_qn / 1000.0) / division
        return int(round(base_ms + (target_tick - base_tick) * ms_per_tick))

    guitar_spans = None
    for name, spans in tracks:
        if name.upper() == "PART GUITAR":
            guitar_spans = spans
            break
    if guitar_spans is None:
        for name, spans in tracks:
            if name.upper() == "T1 GEMS":
                guitar_spans = spans
                break
    if guitar_spans is None:
        raise RuntimeError("No 'PART GUITAR' track found in notes.mid!")

    diff_ranges = [
        ("Easy", 60),
        ("Medium", 72),
        ("Hard", 84),
        ("Expert", 96),
    ]
    sustain_threshold = max(1, division // 3)
    result = []
    for out_sec, base_pitch in diff_ranges:
        notes_map = {}
        dropped_neg = 0
        for start_tick, end_tick, pitch in guitar_spans:
            if base_pitch <= pitch <= base_pitch + 4:
                lane = pitch - base_pitch
                if lane == 4:
                    lane = 3
                ms = tick_to_ms(start_tick) + shift_ms
                if ms < 0:
                    dropped_neg += 1
                    continue
                if end_tick - start_tick > sustain_threshold:
                    duration_ms = max(0, (tick_to_ms(end_tick) + shift_ms) - ms)
                else:
                    duration_ms = 0
                key = (ms, lane)
                if key not in notes_map or duration_ms > notes_map[key]:
                    notes_map[key] = duration_ms

        if dropped_neg > 0:
            print(f"Info: [{out_sec}] dropped {dropped_neg} note(s) with time < 0 ms after shift ({shift_ms} ms).")

        notes = [(ms, lane, dur) for (ms, lane), dur in notes_map.items()]
        notes.sort(key=lambda x: (x[0], x[1]))
        if len(notes) > max_notes:
            print(f"Warning: [{out_sec}] notes ({len(notes)}) exceeds {max_notes}, truncating.")
            notes = notes[:max_notes]
        if notes:
            print(f"MIDI Section [{out_sec}]: {len(notes)} notes")
            result.append((out_sec, notes))

    if not result:
        raise RuntimeError("No guitar notes found in PART GUITAR track of notes.mid!")
    return result


def encode_vlq(value):
    buf = [value & 0x7F]
    value >>= 7
    while value > 0:
        buf.append((value & 0x7F) | 0x80)
        value >>= 7
    buf.reverse()
    return bytes(buf)


def write_midi(notes, midi_out):
    # SMF Type 0, division = 500 ticks/quarter, tempo = 500000 us/quarter (120 BPM)
    # => 1 tick = 1 millisecond exactly
    events = []
    # Tempo meta-event at tick 0
    events.append((0, 0, b"\xFF\x51\x03\x07\xA1\x20"))
    # Program Change ch 0 -> 29 (Overdriven Guitar)
    events.append((0, 1, bytes([0xC0, 29])))

    lane_pitches = [52, 55, 57, 59]  # E3, G3, A3, B3
    max_ms = 0
    for ms, lane, dur in notes:
        pitch = lane_pitches[lane % 4]
        note_dur = max(120, dur)
        events.append((ms, 3, bytes([0x90, pitch, 100])))
        events.append((ms + note_dur, 2, bytes([0x80, pitch, 0])))
        if ms + note_dur > max_ms:
            max_ms = ms + note_dur

    # Drums on channel 9 every 500 ms (quarter note at 120 BPM)
    beat_idx = 0
    t = 0
    while t <= max_ms + 500:
        drum_note = 36 if (beat_idx % 2 == 0) else 38  # Kick / Snare
        events.append((t, 3, bytes([0x99, drum_note, 90])))
        events.append((t + 80, 2, bytes([0x89, drum_note, 0])))
        events.append((t, 3, bytes([0x99, 42, 65])))  # Closed Hi-Hat
        events.append((t + 60, 2, bytes([0x89, 42, 0])))
        t += 500
        beat_idx += 1

    events.sort(key=lambda e: (e[0], e[1]))

    track_data = bytearray()
    last_tick = 0
    for tick, _prio, payload in events:
        delta = max(0, tick - last_tick)
        track_data.extend(encode_vlq(delta))
        track_data.extend(payload)
        last_tick = tick

    # End of Track meta-event
    track_data.extend(b"\x00\xFF\x2F\x00")

    mthd = struct.pack(">4sIHHH", b"MThd", 6, 0, 1, 500)
    mtrk = struct.pack(">4sI", b"MTrk", len(track_data)) + bytes(track_data)

    with open(midi_out, "wb") as f:
        f.write(mthd)
        f.write(mtrk)
    size_kb = os.path.getsize(midi_out) / 1024.0
    print(f"Saved MIDI: {midi_out} ({size_kb:.2f} KB)")


def read_vlq(data, pos):
    value = 0
    while pos < len(data):
        b = data[pos]
        pos += 1
        value = (value << 7) | (b & 0x7F)
        if not (b & 0x80):
            break
    return value, pos


def clean_midi_file(midi_in, midi_out, max_channels=8):
    with open(midi_in, "rb") as f:
        raw = f.read()

    if len(raw) < 14 or raw[0:4] != b"MThd":
        raise ValueError(f"Invalid MIDI header in {midi_in}")

    hdr_len = struct.unpack(">I", raw[4:8])[0]
    fmt, num_tracks, division = struct.unpack(">HHH", raw[8:14])
    pos = 8 + hdr_len

    all_events = []
    channel_note_counts = [0] * 16
    sysex_dropped = 0
    event_seq = 0

    for _track_idx in range(num_tracks):
        if pos + 8 > len(raw):
            break
        chunk_id = raw[pos:pos + 4]
        chunk_len = struct.unpack(">I", raw[pos + 4:pos + 8])[0]
        pos += 8
        track_end = min(len(raw), pos + chunk_len)

        if chunk_id != b"MTrk":
            pos = track_end
            continue

        abs_tick = 0
        running_status = 0
        tpos = pos

        while tpos < track_end:
            delta, tpos = read_vlq(raw, tpos)
            abs_tick += delta
            if tpos >= track_end:
                break

            b = raw[tpos]
            if b == 0xFF:
                running_status = 0
                tpos += 1
                if tpos >= track_end:
                    break
                meta_type = raw[tpos]
                tpos += 1
                mlen, tpos = read_vlq(raw, tpos)
                mdata = raw[tpos:tpos + mlen]
                tpos += mlen
                if meta_type == 0x2F:
                    break
                if meta_type in (0x51, 0x58, 0x59):
                    payload = bytes([0xFF, meta_type]) + encode_vlq(len(mdata)) + mdata
                    all_events.append((abs_tick, 0, event_seq, None, payload))
                    event_seq += 1
            elif b in (0xF0, 0xF7):
                running_status = 0
                tpos += 1
                slen, tpos = read_vlq(raw, tpos)
                tpos += slen
                sysex_dropped += 1
            else:
                if b & 0x80:
                    status = b
                    tpos += 1
                    if status < 0xF0:
                        running_status = status
                else:
                    if running_status == 0:
                        break
                    status = running_status

                msg_type = status & 0xF0
                ch = status & 0x0F

                if msg_type in (0xC0, 0xD0):
                    if tpos >= track_end:
                        break
                    d1 = raw[tpos]
                    tpos += 1
                    payload = bytes([status, d1])
                    prio = 1 if msg_type == 0xC0 else 3
                elif msg_type in (0x80, 0x90, 0xA0, 0xB0, 0xE0):
                    if tpos + 1 >= track_end:
                        break
                    d1 = raw[tpos]
                    d2 = raw[tpos + 1]
                    tpos += 2
                    payload = bytes([status, d1, d2])
                    if msg_type == 0x90 and d2 > 0:
                        channel_note_counts[ch] += 1
                        prio = 4
                    elif msg_type == 0x80 or (msg_type == 0x90 and d2 == 0):
                        prio = 2
                    else:
                        prio = 1
                else:
                    continue

                all_events.append((abs_tick, prio, event_seq, ch, payload))
                event_seq += 1

        pos = track_end

    kept_channels = set()
    if channel_note_counts[9] > 0:
        kept_channels.add(9)

    melodic_ranked = sorted(
        [(cnt, ch) for ch, cnt in enumerate(channel_note_counts) if ch != 9 and cnt > 0],
        reverse=True,
    )
    for _cnt, ch in melodic_ranked:
        if len(kept_channels) >= max_channels:
            break
        kept_channels.add(ch)

    filtered_events = [
        (tick, prio, seq, payload)
        for tick, prio, seq, ch, payload in all_events
        if ch is None or ch in kept_channels
    ]
    filtered_events.sort(key=lambda e: (e[0], e[1], e[2]))

    track_data = bytearray()
    last_tick = 0
    for tick, _prio, _seq, payload in filtered_events:
        delta = max(0, tick - last_tick)
        track_data.extend(encode_vlq(delta))
        track_data.extend(payload)
        last_tick = tick

    track_data.extend(b"\x00\xFF\x2F\x00")

    mthd = struct.pack(">4sIHHH", b"MThd", 6, 0, 1, division)
    mtrk = struct.pack(">4sI", b"MTrk", len(track_data)) + bytes(track_data)

    with open(midi_out, "wb") as f:
        f.write(mthd)
        f.write(mtrk)

    in_kb = len(raw) / 1024.0
    out_kb = os.path.getsize(midi_out) / 1024.0
    kept_str = ",".join(str(c + 1) for c in sorted(kept_channels))
    print(
        f"Cleaned MIDI (Type {fmt} -> Type 0): {in_kb:.1f} KB -> {out_kb:.1f} KB | "
        f"channels kept [{kept_str}] | SysEx removed: {sysex_dropped}"
    )


def find_existing_midi(song_dir):
    candidates = []
    for name in sorted(os.listdir(song_dir)):
        low = name.lower()
        if low.endswith(".mid") or low.endswith(".midi"):
            if low == "track.mid":
                continue
            candidates.append(os.path.join(song_dir, name))
    if candidates:
        return candidates[0]
    track_mid = os.path.join(song_dir, "track.mid")
    if os.path.exists(track_mid):
        return track_mid
    return None


def find_audio(song_dir, base_name):
    for ext in [".ogg", ".opus", ".mp3", ".wav"]:
        candidate = os.path.join(song_dir, base_name + ext)
        if os.path.exists(candidate):
            return candidate
    return None


def convert_folder(
    song_dir,
    out_dir=None,
    difficulty="MediumSingle",
    max_notes=1024,
    synth_midi=False,
    shift_ms=0,
    clean_midi=False,
):
    chart_path = os.path.join(song_dir, "notes.chart")
    midi_chart_path = os.path.join(song_dir, "notes.mid")
    if os.path.exists(chart_path):
        sections = parse_all_difficulties(chart_path, max_notes=max_notes, shift_ms=shift_ms)
    elif os.path.exists(midi_chart_path):
        sections = parse_midi_difficulties(midi_chart_path, max_notes=max_notes, shift_ms=shift_ms)
    else:
        raise FileNotFoundError(f"Neither notes.chart nor notes.mid found in: {song_dir}")

    if out_dir is None:
        out_dir = os.path.join(song_dir, "symbian_export")
    os.makedirs(out_dir, exist_ok=True)

    txt_out = os.path.join(out_dir, "track.txt")
    with open(txt_out, "w", encoding="ascii") as f:
        f.write("# Generated for Symbian Rhythm Game\n")
        for sec_name, notes in sections:
            f.write(f"[{sec_name}]\n")
            for ms, lane, dur in notes:
                f.write(f"{ms} {lane} {dur}\n")
    print(f"Saved chart: {txt_out}")

    midi_out = os.path.join(out_dir, "track.mid")
    if synth_midi:
        diff_short = difficulty.replace("Single", "")
        chosen_notes = sections[0][1]
        for sec_name, notes in sections:
            if sec_name.lower() == diff_short.lower():
                chosen_notes = notes
                break
        write_midi(chosen_notes, midi_out)
        return

    existing_mid = find_existing_midi(song_dir)
    if existing_mid:
        if clean_midi:
            clean_midi_file(existing_mid, midi_out)
        elif os.path.abspath(existing_mid) != os.path.abspath(midi_out):
            shutil.copy2(existing_mid, midi_out)
            size_kb = os.path.getsize(midi_out) / 1024.0
            print(f"Copied MIDI: {os.path.basename(existing_mid)} -> {midi_out} ({size_kb:.2f} KB)")
        else:
            print(f"Using existing MIDI: {midi_out}")

    song_audio = find_audio(song_dir, "song")
    guitar_audio = find_audio(song_dir, "guitar")

    wav_out = os.path.join(out_dir, "track.wav")
    if song_audio and guitar_audio:
        print(f"Mixing audio: {os.path.basename(song_audio)} + {os.path.basename(guitar_audio)}")
        cmd = [
            "ffmpeg", "-y",
            "-i", song_audio,
            "-i", guitar_audio,
            "-filter_complex", "amix=inputs=2:duration=longest",
            "-ac", "1", "-ar", "22050", "-c:a", "adpcm_ima_wav",
            wav_out,
        ]
    else:
        single_audio = song_audio or guitar_audio
        if not single_audio:
            for alt in ["rhythm", "backing", "drums", "bass"]:
                single_audio = find_audio(song_dir, alt)
                if single_audio:
                    break
        if not single_audio:
            if existing_mid:
                return
            print("No audio file (song.*/guitar.*) found in folder.")
            return
        print(f"Converting audio: {os.path.basename(single_audio)}")
        cmd = [
            "ffmpeg", "-y",
            "-i", single_audio,
            "-ac", "1", "-ar", "22050", "-c:a", "adpcm_ima_wav",
            wav_out,
        ]

    ffmpeg_bin = shutil.which("ffmpeg")
    if not ffmpeg_bin and os.path.exists(r"C:\ffmpeg\bin\ffmpeg.exe"):
        ffmpeg_bin = r"C:\ffmpeg\bin\ffmpeg.exe"
    if not ffmpeg_bin:
        print("Error: ffmpeg not found in PATH or C:\\ffmpeg\\bin\\ffmpeg.exe.")
        return

    cmd[0] = ffmpeg_bin
    try:
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        size_kb = os.path.getsize(wav_out) / 1024.0
        print(f"Saved audio (IMA ADPCM 22050Hz Mono): {wav_out} ({size_kb:.1f} KB)")
    except FileNotFoundError:
        print("Error: ffmpeg not found. Convert audio manually to IMA ADPCM WAV (22050 Hz, mono).")
    except subprocess.CalledProcessError as e:
        print(f"Error: ffmpeg failed with exit code {e.returncode}.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Convert Clone Hero notes.chart + audio/MIDI for Symbian MusicSession."
    )
    parser.add_argument("song_folder", help="Path to song folder containing notes.chart")
    parser.add_argument(
        "difficulty",
        nargs="?",
        default="MediumSingle",
        help="Difficulty for --synth-midi (EasySingle|MediumSingle|HardSingle|ExpertSingle)",
    )
    parser.add_argument(
        "--shift",
        type=int,
        default=0,
        help="Time offset in milliseconds added to every note (negative notes are dropped)",
    )
    parser.add_argument(
        "--synth-midi",
        action="store_true",
        help="Synthesize a simple 2-track track.mid from chart notes instead of copying existing .mid",
    )
    parser.add_argument(
        "--clean-midi",
        action="store_true",
        help="Convert existing .mid to SMF Type 0, strip SysEx, and keep up to 8 most active channels",
    )
    args = parser.parse_args()
    convert_folder(
        args.song_folder,
        difficulty=args.difficulty,
        synth_midi=args.synth_midi,
        shift_ms=args.shift,
        clean_midi=args.clean_midi,
    )
