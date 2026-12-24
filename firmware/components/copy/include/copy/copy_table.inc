// The only place interface words live: COPY(id, Swedish, Hong Kong written Chinese, English). {0}, {1} are filled in
// order. Swedish as iOS/SL say it; Chinese as iOS 繁體中文（香港） says it; English as iOS English (US) says it
// (American spelling, owner 2026-12-15; sentence case, 24-hour times). SL text (stops, lines, notices) is never here.
COPY(line, "Linje", "路線", "Line")
COPY(vehicle_subway, "Tunnelbana", "地鐵", "Subway")
// The stop search's filter chip, where "Tunnelbana" doesn't fit.
COPY(vehicle_subway_short, "T-bana", "地鐵", "Subway")
COPY(cancelled, "Inställd", "已取消", "Canceled")
// The big countdown of a cancelled departure with nothing to hand over to, in the number's place, large and red (owner
// 2026-12-13; GLOSSARY "Cancelled trip"): the card's value block keeps the short "Inställd". English "Not running"
// (English added 2026-12-14): "Cancelled", alone or under "Trip", is wider than the ring leaves at its state size.
COPY(cancelled_trip, "Inställd resa", "班次已取消", "Not running")
COPY(commute, "Resväg", "上班路線", "Commute")
COPY(leave_in, "Gå om {0} min", "距離出門 {0} 分鐘", "Leave in {0} min")
COPY(leave_now, "Gå nu", "立即出門", "Leave now")
// Leave now on a Resväg card, a Tidtabell row and the big countdown (owner 2026-12-13): one word in the number's place,
// in its type, green.
COPY(leave_go, "Gå", "出門", "Go")
// A long leave countdown's parts (A12, owner 2026-12-09): hours and minutes from 60 min, days and hours from 24 h, a
// space between the parts ("2h 15min", "4d 7h"; Chinese spaced as its minute form, "2 小時 15 分鐘"). In a value block
// the larger part is the value and the smaller the unit; on the big countdown two lines.
COPY(duration_days_part, "{0}d", "{0} 日", "{0}d")
COPY(duration_hours_part, "{0}h", "{0} 小時", "{0}h")
COPY(duration_minutes_part, "{0}min", "{0} 分鐘", "{0}min")
// A favourite stop without a walk time (E2): the value counts to the departure, not to leaving home, and says so.
COPY(departs_in, "Avgår om {0} min", "距離開出 {0} 分鐘", "Departs in {0} min")
// English "Leaving" (owner 2026-12-15): "Departs now" set the Tidtabell slot and took the destination's room.
COPY(departs_now, "Avgår nu", "即將開出", "Leaving")
// The later line never repeats this word; it shows plain times (spec "Commute card", L3).
COPY(leave_at, "Gå {0}", "{0} 出門", "Leave at {0}")
COPY(updated_at, "Uppdaterad {0}", "更新於 {0}", "Updated {0}")
COPY(settings, "Inställningar", "設定", "Settings")
COPY(search, "Sök", "搜尋", "Search")
COPY(cancel, "Avbryt", "取消", "Cancel")
COPY(back, "Tillbaka", "返回", "Back")
// The page under Allmänt with "Börja om" (GLOSSARY "Reset page"), as iOS's "Överför eller återställ".
COPY(reset, "Återställ", "重設", "Reset")
COPY(done, "Klar", "完成", "Done")
COPY(appearance, "Utseende", "外觀", "Appearance")
COPY(auto_dim, "Automatisk nedtoning", "自動調暗", "Auto-dim")
// The pause line and the Paus row's value (owner 2026-12-15): when the commutes resume. {0} is the first day back as
// the short date ("mån 14 dec", "12月14日 週一"; GLOSSARY "First day back"), never the last paused day.
COPY(resumes_on, "Återupptas {0}", "{0} 恢復", "Resumes {0}")
COPY(skipped_day, "Ingen resa {0}: {1}", "{0}（{1}）沒有行程", "No trip on {0}: {1}")
COPY(setup_wifi_title, "Wi-Fi", "Wi-Fi", "Wi-Fi")
COPY(birthday, "Födelsedag", "生日", "Birthday")
COPY(happy_birthday, "Grattis på födelsedagen!", "生日快樂！", "Happy birthday!")
// The user's own birthday with a name (owner 2026-12-10; the words a ruling): {0} the name as typed.
COPY(happy_birthday_named, "Grattis på födelsedagen, {0}!", "{0}，生日快樂！", "Happy birthday, {0}!")
COPY(birthday_of, "{0} födelsedag", "{0} 生日", "{0} birthday")
COPY(names_of_two, "{0} och {1}", "{0} 和 {1}", "{0} and {1}")
COPY(name, "Namn", "名字", "Name")
COPY(continue_button, "Fortsätt", "繼續", "Continue")
// English in its own words in every language (H4, owner 2026-12-14).
COPY(language_english, "English", "English", "English")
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
// The enterprise network's title, before any try: {0} the network.
COPY(wifi_cant_join, "Kan inte ansluta till {0}", "無法連接「{0}」", "Can't join {0}")
// A join that ended in a wrong password, no answer or no time left (the page's title is wifi_cant_join).
COPY(wifi_cant_join_detail, "Check the password and that the router is on, then try again.", "Check the password and that the router is on, then try again.", "Check the password and that the router is on, then try again.")
// The same title when no network name is known.
COPY(wifi_cant_join_unnamed, "Can't join the network", "Can't join the network", "Can't join the network")
COPY(wifi_none_found, "Inga nätverk hittades", "找不到網絡", "No networks found")
COPY(wifi_enterprise_detail, "Nätverket kräver användarnamn och lösenord, som skärmen inte kan använda.", "此網絡需要用戶名稱及密碼，螢幕無法使用。", "This network needs a username and password, which the screen can't use.")
COPY(safe_start, "Skärmen startade om flera gånger", "螢幕多次重新啟動", "The screen restarted several times")
COPY(safe_start_detail, "Dina inställningar är sparade.", "你的設定已保存。", "Your settings are saved.")
COPY(ok, "OK", "確定", "OK")
COPY(safe_start_retry, "Starta igen", "重新啟動", "Start again")
COPY(choose_network, "Välj nätverk", "選擇網絡", "Choose network")
COPY(minutes_unit, "min", "分鐘", "min")
COPY(commutes, "Resvägar", "上班路線", "Commutes")
COPY(lines, "Linjer", "路線", "Lines")
COPY(colour_adjustment, "Färgjustering", "色彩調整", "Color adjustment")
// Display pages, the F2/F6 choices, the Wi-Fi network page, favourites list and detail (Task 16).
COPY(never, "Aldrig", "永不", "Never")
COPY(from, "Från", "開始", "From")
COPY(to, "Till", "結束", "To")
// Task 38 Task 12 (owner 2026-12-11/13; GLOSSARY "Cancelled vehicle"): the big countdown's bottom line, red, when SL
// cancels the departure it followed (it hands over to the next; a cancelled connection is a Late arrival since
// 2026-12-13); said as the vehicle being cancelled, never as something the user did. One row per mode, the Swedish adjective agreeing with its
// noun ({0} the departure's timetable time). Replaces cancelled_at.
COPY(vehicle_cancelled_metro, "Tunnelbana för {0} är inställd", "{0} 班地鐵已停駛", "The {0} subway is canceled")
COPY(vehicle_cancelled_commuter_train, "Pendeltåg för {0} är inställt", "{0} 班火車已停駛", "The {0} commuter train is canceled")
COPY(vehicle_cancelled_tram, "Spårvagn för {0} är inställd", "{0} 班電車已停駛", "The {0} tram is canceled")
COPY(vehicle_cancelled_bus, "Buss för {0} är inställd", "{0} 班巴士已停駛", "The {0} bus is canceled")
COPY(vehicle_cancelled_boat, "Båt för {0} är inställd", "{0} 班渡輪已停駛", "The {0} boat is canceled")
COPY(vehicle_cancelled_train, "Tåg för {0} är inställt", "{0} 班火車已停駛", "The {0} train is canceled")
COPY(tab_home, "HOME", "HOME", "HOME")
COPY(tab_routines, "ROUTINES", "ROUTINES", "ROUTINES")
COPY(tab_stats, "STATS", "STATS", "STATS")
COPY(tab_music, "MUSIC", "MUSIC", "MUSIC")
COPY(tab_settings, "SETTINGS", "SETTINGS", "SETTINGS")
COPY(boot_heading, "SIBYL SYSTEM OS", "SIBYL SYSTEM OS", "SIBYL SYSTEM OS")
