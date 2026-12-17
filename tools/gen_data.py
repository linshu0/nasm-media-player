import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SEED = json.load(open(os.path.join(HERE, "seed.json"), encoding="utf-8"))
TRACKS = {t["id"]: t for t in SEED["tracks"]}
FAV = next(p for p in SEED["playlists"] if p["id"] == "fav")["trackIds"]

# 原始原型按标题升序显示
ORDER = ["t3", "t8", "t7", "t1", "t5", "t2", "t10", "t4", "t12", "t11", "t9", "t6"]

LABELS = {
    "s_app_name": "媒体播放器",
    "s_menu_file": "文件",
    "s_menu_play": "播放",
    "s_menu_view": "视图",
    "s_menu_help": "帮助",
    "s_search_placeholder": "搜索歌曲、歌手或专辑",
    "s_local": "本地",
    "s_sidebar_heading": "音乐库",
    "s_nav_all": "全部音乐",
    "s_nav_recent": "最近添加",
    "s_nav_fav": "收藏",
    "s_nav_queue": "播放队列",
    "s_nav_history": "历史",
    "s_playlists_heading": "歌单",
    "s_new_playlist": "新建歌单",
    "s_playlist_name_fmt": "我的歌单 %d",
    "s_playlist_full": "最多创建 4 个歌单（当前版本）",
    "s_playlists_file": "playlists.dat",
    "s_settings_file": "settings.dat",
    "s_history_file": "history.dat",
    "s_metadata_file": "metadata.dat",
    "s_lyrics_file": "lyrics.dat",
    "s_queue_file": "queue.dat",
    "s_custom_order_file": "custom_order.dat",
    "s_state_file": "state.bin",
    "s_mi_add_to_playlist": "添加到歌单",
    "s_mi_settings": "设置…",
    "s_playlist_empty_hint": "请切到全部音乐，在歌曲行尾的 … 中选择「添加到歌单」",
    "s_settings": "设置",
    "s_settings_subtitle": "外观、播放与媒体库",
    "s_settings_back": "返回",
    "s_set_card_appearance": "外观",
    "s_set_card_playback": "播放",
    "s_set_card_library": "媒体库",
    "s_set_card_advanced": "高级",
    "s_set_card_about": "关于",
    "s_set_card_shortcuts": "快捷键",
    "s_set_theme": "主题",
    "s_set_theme_system": "跟随系统",
    "s_set_theme_light": "浅色",
    "s_set_theme_dark": "深色",
    "s_set_repeat": "循环模式",
    "s_set_repeat_all": "列表循环",
    "s_set_repeat_one": "单曲循环",
    "s_set_repeat_none": "不循环",
    "s_set_seek": "跳转步长",
    "s_set_seek_5": "5 秒",
    "s_set_seek_10": "10 秒",
    "s_set_seek_15": "15 秒",
    "s_set_hotkeys": "全局媒体键",
    "s_set_hotkeys_desc": "应用在后台时也响应播放控制",
    "s_set_remember": "记住窗口位置",
    "s_set_remember_desc": "下次启动恢复上次窗口位置和大小",
    "s_set_resume": "记住播放位置",
    "s_set_imported": "已导入曲目",
    "s_set_imported_fmt": "%d 首",
    "s_set_imported_line_fmt": "已导入曲目  %d 首",
    "s_set_playlists": "用户歌单",
    "s_set_playlists_fmt": "%d 个",
    "s_set_playlists_line_fmt": "用户歌单  %d 个",
    "s_set_clear_library": "清空导入媒体库",
    "s_set_clear_history": "清空播放历史",
    "s_set_about_tagline": "纯 NASM x64 · Win32 原生播放器",
    "s_set_about_engine": "音频引擎 BASS",
    "s_set_about_font": "界面字体 HarmonyOS Sans SC",
    "s_set_about_version": "版本 2.2",
    "s_set_about_note": "离线可用 · 本地音乐",
    "s_set_saved": "设置会自动保存",
    "s_set_shortcut_space": "空格",
    "s_set_shortcut_space_desc": "播放 / 暂停",
    "s_set_shortcut_media": "多媒体键",
    "s_set_shortcut_media_desc": "播放控制 / 上一首 / 下一首",
    "s_set_shortcut_wheel": "鼠标滚轮",
    "s_set_shortcut_wheel_desc": "滚动歌曲列表",
    "s_set_shortcut_esc": "Esc",
    "s_set_shortcut_esc_desc": "返回上一视图",
    "s_offline": "本地音乐 · 离线可用",
    "s_header_all": "全部音乐",
    "s_count_12": "12 首",
    "s_play_all": "播放全部",
    "s_random": "随机",
    "s_import": "导入",
    "s_sort_label": "标题（首字母）",
    "s_col_song": "歌曲",
    "s_col_artist": "艺术家",
    "s_col_album": "专辑",
    "s_col_duration": "时长",
    "s_col_format": "格式",
    "s_tab_lyrics": "歌词",
    "s_tab_queue": "队列",
    "s_tab_info": "信息",
    "s_now_unknown": "这首歌还没有歌词",
    "s_num_12": "12",
    "s_num_4": "4",
    "s_num_10": "10",
    "s_num_6": "6",
    "s_num_5": "5",
    "s_zero": "0",
    "s_now": "正在播放",
    "s_lyrics_title": "歌词",
    "s_lyrics_synced": "LRC 已同步",
    "s_edit_lyrics": "编辑歌词",
    "s_queue_title": "播放队列",
    "s_info_title": "歌曲信息",
    "s_unknown_album": "未知专辑",
    "s_window_min": "最小化",
    "s_window_max": "最大化",
    "s_window_restore": "还原",
    "s_window_close": "关闭",
    "s_video": "视频",
    "s_font_harmony": "HarmonyOS Sans SC",
    "s_font_icons": "Segoe Fluent Icons",
    "s_font_file_regular": "assets\\fonts\\HarmonyOS_Sans_SC_Regular.ttf",
    "s_font_file_medium": "assets\\fonts\\HarmonyOS_Sans_SC_Medium.ttf",
    "s_font_file_bold": "assets\\fonts\\HarmonyOS_Sans_SC_Bold.ttf",
    "s_class_name": "MediaPlayerWindowClass",
    "s_reg_personalize": "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
    "s_reg_dwm": "Software\\Microsoft\\Windows\\DWM",
    "s_reg_apps_light": "AppsUseLightTheme",
    "s_reg_accent": "AccentColor",
    "s_error_start": "程序启动失败",
    "s_local_file": "本地文件",
    "s_local_import": "本地导入",
    "s_local_audio": "本地音频",
    "s_open_title": "导入音频文件（可多选）",
    "s_folder_title": "选择要导入的文件夹",
    "s_import_error": "无法播放这个音频文件",
    "s_library_full": "媒体库已满，最多导入 32 个文件",
    "s_count_fmt": "%d 首",
    "s_num_fmt": "%d",
    "s_bass_dll": "bass.dll",
    "s_bassflac_dll": "bassflac.dll",
    "s_bass_aac_dll": "bass_aac.dll",
    "s_bass_fx_dll": "bass_fx.dll",
    "s_search_history_file": "search_history.dat",
    "s_embed_cover_file": "embedded_cover.img",
    "s_library_file": "library.dat",
    "s_mi_open": "导入文件（可多选）",
    "s_mi_import_folder": "导入文件夹…",
    "s_fmt_mp3": "MP3",
    "s_fmt_wav": "WAV",
    "s_fmt_flac": "FLAC",
    "s_fmt_ogg": "OGG",
    "s_fmt_m4a": "M4A",
    "s_fmt_aac": "AAC",
    "s_fmt_wma": "WMA",
    "s_fmt_ape": "APE",
    "s_fmt_opus": "OPUS",
    "s_fmt_aiff": "AIFF",
    "s_ext_mp3": ".mp3",
    "s_ext_wav": ".wav",
    "s_ext_flac": ".flac",
    "s_ext_ogg": ".ogg",
    "s_ext_m4a": ".m4a",
    "s_ext_aac": ".aac",
    "s_ext_wma": ".wma",
    "s_ext_ape": ".ape",
    "s_ext_opus": ".opus",
    "s_ext_aiff": ".aiff",
    "s_ext_aif": ".aif",
    "s_mi_exit": "退出",
    "s_mi_prev": "上一首",
    "s_mi_next": "下一首",
    "s_mi_playpause": "播放 / 暂停",
    "s_mi_random": "随机播放",
    "s_mi_toggle_panel": "显示 / 隐藏歌词面板",
    "s_mi_about": "关于媒体播放器",
    "s_mi_play_now": "立即播放",
    "s_mi_toggle_fav": "收藏 / 取消收藏",
    "s_mi_show_info": "查看歌曲信息",
    "s_mi_toggle_sidebar": "显示 / 隐藏侧栏",
    "s_mi_toggle_mute": "静音 / 取消静音",
    "s_mi_clear_library": "清空导入媒体库",
    "s_clear_confirm": "确定要清空导入的音乐吗？\n不会删除磁盘上的音频文件。",
    "s_import_no_new": "没有新增歌曲（可能已在媒体库中或无法播放）",
    "s_sort_default": "默认排序",
    "s_sort_title": "标题",
    "s_sort_artist": "艺术家",
    "s_sort_album": "专辑",
    "s_sort_duration": "时长",
    "s_about_text": "媒体播放器\n纯 NASM x64 原生汇编界面\n音频引擎：BASS",
    "s_queue_empty": "播放队列为空",
    "s_info_path": "文件路径",
    "s_no_tracks": "这里还没有歌曲",
    "s_dialog_save": "保存",
    "s_dialog_apply": "应用",
    "s_dialog_cancel": "取消",
    "s_meta_dialog_title": "编辑音乐信息",
    "s_meta_label_title": "标题",
    "s_meta_label_artist": "艺术家",
    "s_meta_label_album": "专辑",
    "s_meta_note": "修改只保存到播放器资料库，不会改写音频文件",
    "s_lyrics_dialog_title": "编辑歌词",
    "s_lyrics_hint": "支持 LRC 时间标签，例如 [00:12.34] 歌词",
    "s_prompt_new_playlist": "新建歌单",
    "s_prompt_rename_playlist": "重命名歌单",
    "s_prompt_name_label": "歌单名称",
    "s_mi_edit_lyrics": "编辑歌词…",
    "s_mi_edit_meta": "编辑音乐信息…",
    "s_mi_set_cover": "设置封面…",
    "s_mi_add_queue": "添加到播放队列",
    "s_mi_remove_queue": "从播放队列移除",
    "s_mi_clear_queue": "清空播放队列",
    "s_mi_remove_playlist": "从歌单移除",
    "s_mi_move_up": "上移",
    "s_mi_move_down": "下移",
    "s_mi_rename_playlist": "重命名歌单…",
    "s_mi_delete_playlist": "删除歌单",
    "s_playlist_delete_confirm": "确定要删除这个歌单吗？\n不会删除任何音频文件。",
    "s_sort_format": "格式",
    "s_sort_custom": "自定义顺序",
    "s_sort_asc": "升序",
    "s_sort_desc": "降序",
    "s_info_edit": "编辑信息",
    "s_info_cover": "选择封面",
    "s_cover_pick_title": "选择封面图片",
    "s_tray_show": "显示主窗口",
    "s_lrc_line_fmt": "[%02d:%02d.%01d]%s\r\n",
    "s_mi_speed": "播放速度",
    "s_ab_set_a": "设置 A 点",
    "s_ab_set_b": "设置 B 点",
    "s_ab_clear": "清除 A-B 循环",
    "s_speed_50": "0.5x",
    "s_speed_75": "0.75x",
    "s_speed_100": "1.0x",
    "s_speed_125": "1.25x",
    "s_speed_150": "1.5x",
    "s_speed_200": "2.0x",
    "s_mi_eq": "音效",
    "s_mi_fade": "淡入淡出",
    "s_mi_desktop_lyrics": "桌面歌词",
    "s_class_lyrics": "MediaPlayerDesktopLyricsClass",
    "s_lyrics_window_title": "桌面歌词",
    "s_desktop_no_lyrics": "暂无歌词",
    "s_smtc_class": "Windows.Media.SystemMediaTransportControls",
    "s_dpi_env": "MP_DPI_OVERRIDE",
    "s_eq_off": "关闭",
    "s_eq_bass": "低音增强",
    "s_eq_vocal": "人声",
    "s_eq_treble": "高音增强",
    "s_eq_pop": "流行",
    "s_eq_custom": "自定义…",
    "s_eq_dialog_title": "自定义均衡器",
    "s_eq_low": "低频",
    "s_eq_mid": "中频",
    "s_eq_high": "高频",
    "s_eq_value_fmt": "%s  %s%d.%d dB",
    "s_eq_plus": "+",
    "s_eq_minus": "-",
    "s_eq_hint": "拖动滑块调整三段增益，点击应用后立即生效",
    "s_menu_speed": "速度",
    "s_menu_eq": "EQ",
    "s_search_history_empty": "暂无搜索历史",
    "s_search_history_clear": "清除搜索历史",
    "s_mi_font_size": "界面字号",
    "s_font_90": "小 (90%)",
    "s_font_100": "标准 (100%)",
    "s_font_110": "大 (110%)",
    "s_font_120": "特大 (120%)",
    "s_mi_density": "列表密度",
    "s_density_normal": "标准",
    "s_density_compact": "紧凑",
    "s_density_loose": "宽松",
    "s_set_search_placeholder": "搜索设置",
    "s_set_search_found": "仅显示匹配的设置项",
    "s_set_search_none": "没有找到匹配的设置项",
    "s_empty_import_file": "导入文件",
    "s_empty_import_folder": "导入文件夹",
    "s_empty_import_hint": "导入本地音频开始播放",
    "s_demo_badge": "演示",
    "s_set_font_size": "字号",
    "s_set_density": "密度",
    "s_font_short_90": "90",
    "s_font_short_100": "100",
    "s_font_short_110": "110",
    "s_font_short_120": "120",
}

ICONS = {
    "s_ico_library": 0xE8F1,
    "s_ico_add": 0xE710,
    "s_ico_heart": 0xEB51,
    "s_ico_heart_fill": 0xEB52,
    "s_ico_list": 0xEA37,
    "s_ico_history": 0xE81C,
    "s_ico_folder": 0xE8B7,
    "s_ico_search": 0xE721,
    "s_ico_settings": 0xE713,
    "s_ico_more": 0xE712,
    "s_ico_play": 0xE768,
    "s_ico_pause": 0xE769,
    "s_ico_prev": 0xE892,
    "s_ico_next": 0xE893,
    "s_ico_shuffle": 0xE8B1,
    "s_ico_repeat_all": 0xE8EE,
    "s_ico_repeat_one": 0xE8ED,
    "s_ico_volume": 0xE767,
    "s_ico_mute": 0xE74F,
    "s_ico_lyrics": 0xED1E,
    "s_ico_panel": 0xE8A0,
    "s_ico_expand": 0xE740,
    "s_ico_sort": 0xE8CB,
    "s_ico_chevron_down": 0xE70D,
    "s_ico_edit": 0xE70F,
    "s_ico_minimize": 0xE921,
    "s_ico_maximize": 0xE922,
    "s_ico_restore": 0xE923,
    "s_ico_close": 0xE8BB,
    "s_ico_musicnote": 0xEC4F,
    "s_ico_video": 0xE714,
    "s_ico_clock": 0xE917,
    "s_ico_sort_legacy": 0xE8CB,
    "s_ico_subtitles": 0xED1E,
    "s_ico_upload": 0xE898,
    "s_ico_viewall": 0xE8A9,
    "s_ico_back": 0xE72B,
}

RAW_STRINGS = {
    "s_audio_filter": [
        "音频文件",
        "*.mp3;*.wav;*.flac;*.aac;*.m4a;*.ogg;*.wma;*.ape;*.opus;*.aiff;*.aif",
        "所有文件",
        "*.*",
    ],
    "s_image_filter": [
        "图片文件",
        "*.png;*.jpg;*.jpeg;*.bmp;*.gif",
        "所有文件",
        "*.*",
    ],
}


def utf16_units(text):
    units = []
    for ch in text:
        cp = ord(ch)
        if cp <= 0xFFFF:
            units.append(cp)
        else:
            cp -= 0x10000
            units.append(0xD800 + (cp >> 10))
            units.append(0xDC00 + (cp & 0x3FF))
    return units


def emit_strings(out, label, text):
    units = utf16_units(text) + [0]
    out.append(f"{label}:")
    for i in range(0, len(units), 16):
        chunk = units[i:i + 16]
        out.append("    dw " + ", ".join(f"0x{u:04X}" for u in chunk))
    return label


def colorref_from_hex(hex_color):
    r = int(hex_color[1:3], 16)
    g = int(hex_color[3:5], 16)
    b = int(hex_color[5:7], 16)
    return (b << 16) | (g << 8) | r


def emit_icon(out, label, cp):
    out.append(f"{label}:")
    out.append(f"    dw 0x{cp:04X}, 0")


def emit_view(out, label, track_ids):
    idxs = [ORDER.index(tid) for tid in track_ids]
    out.append(f"{label}:")
    for i in range(0, len(idxs), 16):
        out.append("    dd " + ", ".join(str(v) for v in idxs[i:i + 16]))
    out.append(f"{label}_count equ {len(idxs)}")


def main():
    out = []
    out.append("; 由 tools/gen_data.py 自动生成，勿手改。")
    out.append("; 字符串为 UTF-16LE，NASM 源文件使用 UTF-8。")
    out.append("")
    for label, text in LABELS.items():
        emit_strings(out, label, text)
    for label, cp in ICONS.items():
        emit_icon(out, label, cp)
    for label, segments in RAW_STRINGS.items():
        out.append(f"{label}:")
        for seg in segments:
            units = utf16_units(seg) + [0]
            for k in range(0, len(units), 16):
                chunk = units[k:k + 16]
                out.append("    dw " + ", ".join(f"0x{u:04X}" for u in chunk))
        out.append("    dw 0x0000")
    for i in range(1, 65):
        emit_strings(out, f"s_idx_{i}", str(i))
    out.append("")

    fav_positions = [i for i, tid in enumerate(ORDER) if tid in FAV]
    c_offsets = [0, 0, 0]
    for idx, tid in enumerate(ORDER):
        t = TRACKS[tid]
        emit_strings(out, f"s_title_{idx}", t["title"])
        emit_strings(out, f"s_artist_{idx}", t["artist"])
        emit_strings(out, f"s_album_{idx}", t["album"])
        emit_strings(out, f"s_format_{idx}", t["format"])
        lyrics = t.get("lyrics") or []
        for j, line in enumerate(lyrics):
            emit_strings(out, f"s_lyr_{idx}_{j}", line["text"])
        for j in range(max(0, 10 - len(lyrics))):
            emit_strings(out, f"s_lyr_pad_{idx}_{j}", "")
        out.append("")
    out.append("; 歌词数组：每项 16 字节 (tenths:dd, pad:dd, text:q)")

    for idx, tid in enumerate(ORDER):
        t = TRACKS[tid]
        lyrics = t.get("lyrics") or []
        out.append(f"lyrics_{idx}:")
        for j, line in enumerate(lyrics):
            tenths = int(round(float(line["t"]) * 10))
            out.append(f"    dd {tenths}")
            out.append("    dd 0")
            out.append(f"    dq s_lyr_{idx}_{j}")
        out.append("")
        out.append(f"lyrics_{idx}_count equ {len(lyrics)}")
        out.append("")

    out.append("; 曲目结构 72 字节：")
    out.append("; 0 title, 8 artist, 16 album, 24 format, 32 duration, 36 lyric_count,")
    out.append("; 40 lyrics, 48 base_color, 52 high_color, 56 dark_color, 60 favorite, 64 file_path")
    out.append("tracks:")
    for idx, tid in enumerate(ORDER):
        t = TRACKS[tid]
        accents = t.get("accent") or ["#0A59F7", "#0A59F7", "#0A59F7"]
        base = colorref_from_hex(accents[1])
        high = colorref_from_hex(accents[2])
        dark = colorref_from_hex(accents[0])
        fav = 1 if idx in fav_positions else 0
        out.append("    dq s_title_%d, s_artist_%d, s_album_%d, s_format_%d" % (idx, idx, idx, idx))
        out.append("    dd %d, %d" % (int(t["duration"]), len(t.get("lyrics") or [])))
        out.append("    dq lyrics_%d" % idx)
        out.append("    dd 0x%08X, 0x%08X, 0x%08X" % (base, high, dark))
        out.append("    db %d, 0, 0, 0" % fav)
        out.append("    dq 0")
    out.append("")
    out.append("; 播放历史初始顺序（dd 为 ORDER 中的曲目索引）")
    history_ids = ["t1", "t10", "t2", "t4", "t6", "t8"]
    emit_view(out, "base_history", history_ids)
    out.append("")
    out.append("TRACK_COUNT equ 12")
    out.append("TRACK_SIZE equ 72")
    out.append("INITIAL_TRACK equ 3")
    out.append("INITIAL_POS_TENTHS equ 524")
    out.append("INITIAL_TRACK_DURATION equ 227")
    out.append("")
    out.append("; 初始列表顺序与当前界面是一致的；后续可按导航切换")
    for idx in range(12):
        pass
    target = os.path.join(HERE, "..", "src", "data.inc")
    with open(target, "w", encoding="utf-8") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", os.path.abspath(target))


if __name__ == "__main__":
    main()
