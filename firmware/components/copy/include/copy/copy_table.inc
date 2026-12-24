// The only place interface words live: COPY(id, Swedish, Hong Kong written Chinese, English). {0}, {1} are filled in
// order. Swedish as iOS/SL say it; Chinese as iOS 繁體中文（香港） says it; English as iOS English (US) says it
// (American spelling, owner 2026-12-15; sentence case, 24-hour times). SL text (stops, lines, notices) is never here.
COPY(line, "Linje", "路線", "Line")
COPY(cancelled, "Inställd", "已取消", "Canceled")
COPY(commute, "Resväg", "上班路線", "Commute")
COPY(leave_in, "Gå om {0} min", "距離出門 {0} 分鐘", "Leave in {0} min")
COPY(leave_now, "Gå nu", "立即出門", "Leave now")
// A favourite stop without a walk time (E2): the value counts to the departure, not to leaving home, and says so.
COPY(departs_in, "Avgår om {0} min", "距離開出 {0} 分鐘", "Departs in {0} min")
// English "Leaving" (owner 2026-12-15): "Departs now" set the Tidtabell slot and took the destination's room.
COPY(departs_now, "Avgår nu", "即將開出", "Leaving")
// The later line never repeats this word; it shows plain times (spec "Commute card", L3).
COPY(leave_at, "Gå {0}", "{0} 出門", "Leave at {0}")
COPY(settings, "Inställningar", "設定", "Settings")
COPY(search, "Sök", "搜尋", "Search")
COPY(back, "Tillbaka", "返回", "Back")
COPY(status_not_paired, "NOT PAIRED", "NOT PAIRED", "NOT PAIRED")
// The page under Allmänt with "Börja om" (GLOSSARY "Reset page"), as iOS's "Överför eller återställ".
COPY(reset, "Återställ", "重設", "Reset")
COPY(done, "Klar", "完成", "Done")
// The keyboard's space key: its word (the key itself types a space).
COPY(key_space, "Space", "Space", "Space")
COPY(appearance, "Utseende", "外觀", "Appearance")
COPY(setup_wifi_title, "Wi-Fi", "Wi-Fi", "Wi-Fi")
COPY(birthday, "Födelsedag", "生日", "Birthday")
COPY(name, "Namn", "名字", "Name")
COPY(wifi_choose, "Välj ditt nätverk", "選擇你的網絡", "Choose your network")
COPY(wifi_not_listed, "Ser du inte ditt nätverk?", "找不到你的網絡？", "Don't see your network?")
COPY(password, "Lösenord", "密碼", "Password")
COPY(show_password, "Visa", "顯示", "Show")
COPY(hide_password, "Dölj", "隱藏", "Hide")
COPY(join, "Anslut", "加入", "Join")
COPY(wifi_5ghz_detail, "Skärmen kan bara använda 2,4 GHz-nätverk. Ett nätverk som bara sänder på 5 GHz syns inte här.", "螢幕只可使用 2.4 GHz 網絡，只用 5 GHz 的網絡不會顯示。", "The screen can only use 2.4 GHz networks. A network that only broadcasts on 5 GHz doesn't appear here.")
COPY(wifi_5ghz_fix, "Slå på 2,4 GHz i routern, eller be någon om hjälp.", "請在路由器開啟 2.4 GHz，或找人幫忙。", "Turn on 2.4 GHz in the router, or ask someone for help.")
COPY(wifi_joining, "Ansluter…", "正在加入…", "Joining…")
COPY(wifi_wrong_password, "Felaktigt lösenord", "密碼不正確", "Incorrect password")
// A join that failed or got no answer (a refused password has its own error line); the page's title is wifi_cant_join_unnamed.
COPY(wifi_cant_join_detail, "Check that the router is on and in range, then try again.", "Check that the router is on and in range, then try again.", "Check that the router is on and in range, then try again.")
// The can't-join page's title (the network's name is the header's title).
COPY(wifi_cant_join_unnamed, "Can't join the network", "Can't join the network", "Can't join the network")
COPY(wifi_none_found, "Inga nätverk hittades", "找不到網絡", "No networks found")
COPY(safe_start, "Skärmen startade om flera gånger", "螢幕多次重新啟動", "The screen restarted several times")
COPY(safe_start_detail, "Dina inställningar är sparade.", "你的設定已保存。", "Your settings are saved.")
COPY(ok, "OK", "確定", "OK")
COPY(safe_start_retry, "Starta igen", "重新啟動", "Start again")
COPY(try_again, "Try again", "Try again", "Try again")
COPY(minutes_unit, "min", "分鐘", "min")
COPY(commutes, "Resvägar", "上班路線", "Commutes")
COPY(lines, "Linjer", "路線", "Lines")
// Display pages, the F2/F6 choices, the Wi-Fi network page, favourites list and detail (Task 16).
COPY(never, "Aldrig", "永不", "Never")
COPY(from, "Från", "開始", "From")
COPY(to, "Till", "結束", "To")
COPY(tab_home, "HOME", "HOME", "HOME")
COPY(tab_routines, "ROUTINES", "ROUTINES", "ROUTINES")
COPY(tab_stats, "STATS", "STATS", "STATS")
COPY(tab_music, "MUSIC", "MUSIC", "MUSIC")
COPY(tab_settings, "SETTINGS", "SETTINGS", "SETTINGS")
COPY(boot_heading, "SIBYL SYSTEM OS", "SIBYL SYSTEM OS", "SIBYL SYSTEM OS")
// Layers and the confirm box (GLOSSARY "Layer").
COPY(cancel, "Cancel", "Cancel", "Cancel")
COPY(close, "Close", "Close", "Close")
