// The only place interface words live: COPY(id, Swedish, Hong Kong written Chinese, English). {0}, {1} are filled in
// order. Swedish as iOS/SL say it; Chinese as iOS 繁體中文（香港） says it; English as iOS English (US) says it
// (American spelling, owner 2026-12-15; sentence case, 24-hour times). SL text (stops, lines, notices) is never here.
COPY(stop, "Hållplats", "車站", "Stop")
COPY(line, "Linje", "路線", "Line")
COPY(direction, "mot {0}", "往 {0}", "toward {0}")
COPY(vehicle_subway, "Tunnelbana", "地鐵", "Subway")
// The stop search's filter chip, where "Tunnelbana" doesn't fit.
COPY(vehicle_subway_short, "T-bana", "地鐵", "Subway")
COPY(vehicle_bus, "Buss", "巴士", "Bus")
COPY(vehicle_commuter_train, "Pendeltåg", "通勤火車", "Commuter train")
COPY(vehicle_local_train, "Lokalbana", "地區鐵路", "Local train")
COPY(vehicle_tram, "Spårvagn", "電車", "Tram")
COPY(vehicle_boat, "Båt", "渡輪", "Boat")
COPY(departure, "Avgång", "班次", "Departure")
COPY(delayed, "Försenad", "延誤", "Delayed")
COPY(cancelled, "Inställd", "已取消", "Canceled")
// The big countdown of a cancelled departure with nothing to hand over to, in the number's place, large and red (owner
// 2026-12-13; GLOSSARY "Cancelled trip"): the card's value block keeps the short "Inställd". English "Not running"
// (English added 2026-12-14): "Cancelled", alone or under "Trip", is wider than the ring leaves at its state size.
COPY(cancelled_trip, "Inställd resa", "班次已取消", "Not running")
COPY(delayed_by, "Försenad {0} min", "延誤 {0} 分鐘", "Delayed {0} min")
COPY(commute, "Resväg", "上班路線", "Commute")
COPY(walk_time, "Gångtid", "步行時間", "Walking time")
COPY(walk_from_home, "Gångtid hemifrån", "由家步行時間", "Walking time from home")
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
// The missed departure's alternative row (A6, A9): "07:51 ● 17 Missad".
COPY(missed, "Missad", "錯過了", "Missed")
// The big countdown after the departure it showed has left: it shows the next one and says so (B5).
COPY(missed_at, "{0} missad", "{0} 錯過了", "{0} missed")
// A favourite stop without a walk time (E2): the value counts to the departure, not to leaving home, and says so.
COPY(departs_in, "Avgår om {0} min", "距離開出 {0} 分鐘", "Departs in {0} min")
// English "Leaving" (owner 2026-12-15): "Departs now" set the Tidtabell slot and took the destination's room.
COPY(departs_now, "Avgår nu", "即將開出", "Leaving")
// The later line never repeats this word; it shows plain times (spec "Commute card", L3).
COPY(leave_at, "Gå {0}", "{0} 出門", "Leave at {0}")
// The late mark (A5): this departure arrives after the user's own time, the day's target (D1). The late section
// header's words, no time (owner 2026-12-15).
COPY(late, "Du kommer för sent", "你趕不及", "You'll be late")
COPY(weekly_schedule, "Veckoschema", "每週行程", "Weekly schedule")
COPY(no_commute, "Ingen resa", "沒有行程", "No commute")
// A Saturday or Sunday: the app knows only that it is the weekend, not that the user is off work.
COPY(weekend, "Helg", "週末", "Weekend")
COPY(red_day, "Helgdag", "公眾假期", "Public holiday")
COPY(festival, "Högtid", "節日", "Festival")
COPY(updated_at, "Uppdaterad {0}", "更新於 {0}", "Updated {0}")
COPY(tab_commute, "Resväg", "上班", "Commute")
COPY(tab_favourites, "Tidtabell", "時間表", "Schedule")
COPY(settings, "Inställningar", "設定", "Settings")
COPY(search, "Sök", "搜尋", "Search")
COPY(cancel, "Avbryt", "取消", "Cancel")
COPY(back, "Tillbaka", "返回", "Back")
COPY(start_over, "Börja om", "重新開始", "Start over")
// The edit button in the Resväg and Tidtabell tabs' status bar (GLOSSARY "Edit button"): opens the tab's editing list.
COPY(edit, "Redigera", "編輯", "Edit")
// The settings row and page that hold the system settings' reset (GLOSSARY "General"), as iOS's "Allmänt".
COPY(general, "Allmänt", "一般", "General")
// The page under Allmänt with "Börja om" (GLOSSARY "Reset page"), as iOS's "Överför eller återställ".
COPY(reset, "Återställ", "重設", "Reset")
COPY(done, "Klar", "完成", "Done")
COPY(language, "Språk", "語言", "Language")
COPY(appearance, "Utseende", "外觀", "Appearance")
COPY(brightness, "Ljusstyrka", "亮度", "Brightness")
COPY(favourites_on_no_commute_days, "Tidtabell på dagar utan resa", "沒有行程時顯示時間表", "Schedule on no-commute days")
COPY(favourites_on_no_commute_days_description, "Visar tidtabellen i stället för resvägen till jobbet", "顯示時間表，而不是上班路線", "Shows Schedule instead of your commute")
COPY(appearance_light, "Ljust", "淺色", "Light")
COPY(appearance_dark, "Mörkt", "深色", "Dark")
COPY(auto_dim, "Automatisk nedtoning", "自動調暗", "Auto-dim")
COPY(night_shift, "Night Shift", "夜覽", "Night Shift")
COPY(sleep_schedule, "Viloschema", "睡眠時間表", "Sleep schedule")
// The pause line and the Paus row's value (owner 2026-12-15): when the commutes resume. {0} is the first day back as
// the short date ("mån 14 dec", "12月14日 週一"; GLOSSARY "First day back"), never the last paused day.
COPY(resumes_on, "Återupptas {0}", "{0} 恢復", "Resumes {0}")
COPY(waiting_for_time, "Väntar på klockan", "正在取得時間", "Waiting for the clock")
COPY(no_wifi, "Inget Wi-Fi", "沒有 Wi-Fi", "No Wi-Fi")
// Joining Wi-Fi by itself, after the animated Wi-Fi icon (GLOSSARY): the start-up screen's slow Wi-Fi line, the Wi-Fi
// retry's notice line 1 in place of "Inget Wi-Fi", and the Wi-Fi wait. One phrase for one state (UX review 2026-12-09).
COPY(connecting_wifi, "Ansluter till Wi-Fi…", "正在連接 Wi-Fi…", "Connecting to Wi-Fi…")
COPY(sl_not_answering, "SL svarar inte", "SL 沒有回應", "SL isn't responding")
COPY(line_stopped, "Linjen står still", "路線暫停服務", "Line suspended")
COPY(no_service, "Ingen trafik", "停駛", "No service")
COPY(no_more_departures, "Inga fler avgångar idag", "今天沒有更多班次", "No more departures today")
// A Tidtabell stop status row when its 20 h board has nothing to catch (Task 39 step 5b).
COPY(no_departures, "Inga avgångar", "沒有班次", "No departures")
COPY(timetable_only, "Enligt tidtabell", "按時間表", "Per schedule")
// The offline notice's second line (no Wi-Fi or SL not answering; nothing while online): {0} the last update.
COPY(offline_detail, "Uppdaterad {0} · Tiderna kan ha ändrats", "更新於 {0}・時間可能已更改", "Updated {0} · Times may have changed")
COPY(waiting_for_time_detail, "Nedräkningen visas när klockan är ställd", "時間校正後會顯示倒數", "The countdown appears once the clock is set")
COPY(no_commute_today, "Ingen resa idag", "今天沒有行程", "No commute today")
COPY(skipped_day, "Ingen resa {0}: {1}", "{0}（{1}）沒有行程", "No trip on {0}: {1}")
COPY(resume, "Återuppta", "恢復", "Resume")
COPY(minutes_until, "{0} min", "{0} 分鐘", "{0} min")
COPY(no_favourites, "Inga hållplatser", "沒有車站", "No stops")
COPY(no_favourites_detail, "Spara en hållplats nära hemmet och se dess avgångar här.", "加入家附近的車站，即可在這裏查看下一班車。", "Save a stop near home to see its departures here.")
COPY(add_stop, "Lägg till hållplats", "加入車站", "Add stop")
COPY(setup_wifi_title, "Wi-Fi", "Wi-Fi", "Wi-Fi")
COPY(settings_display_title, "Skärm", "顯示", "Display")
COPY(settings_schedule_title, "Veckoschema", "每週行程", "Weekly schedule")
COPY(settings_language_title, "Språk", "語言", "Language")
COPY(holiday_new_years_day, "Nyårsdagen", "元旦", "New Year's Day")
COPY(holiday_epiphany, "Trettondedag jul", "主顯節", "Epiphany")
COPY(holiday_good_friday, "Långfredagen", "耶穌受難節", "Good Friday")
COPY(holiday_easter_eve, "Påskafton", "復活節前夕", "Easter Eve")
COPY(holiday_easter_sunday, "Påskdagen", "復活節", "Easter Sunday")
COPY(holiday_easter_monday, "Annandag påsk", "復活節星期一", "Easter Monday")
COPY(holiday_may_day, "Första maj", "勞動節", "May Day")
COPY(holiday_ascension, "Kristi himmelsfärdsdag", "耶穌升天節", "Ascension Day")
COPY(holiday_national_day, "Sveriges nationaldag", "瑞典國慶日", "Sweden's National Day")
COPY(holiday_whit_sunday, "Pingstdagen", "聖靈降臨節", "Pentecost")
COPY(holiday_midsummer_day, "Midsommardagen", "仲夏節", "Midsummer Day")
COPY(holiday_all_saints, "Alla helgons dag", "諸聖節", "All Saints' Day")
COPY(holiday_christmas_day, "Juldagen", "聖誕節", "Christmas Day")
COPY(holiday_boxing_day, "Annandag jul", "節禮日", "Day after Christmas")
COPY(holiday_christmas_eve, "Julafton", "平安夜", "Christmas Eve")
COPY(holiday_midsummer_eve, "Midsommarafton", "仲夏節前夕", "Midsummer Eve")
COPY(holiday_new_years_eve, "Nyårsafton", "新年前夕", "New Year's Eve")
COPY(festival_lunar_new_year, "Kinesiskt nyår", "農曆新年", "Chinese New Year")
COPY(festival_lantern, "Lyktfestivalen", "元宵節", "Lantern Festival")
COPY(festival_qingming, "Qingmingfestivalen", "清明節", "Ching Ming Festival")
COPY(festival_dragon_boat, "Drakbåtsfestivalen", "端午節", "Dragon Boat Festival")
COPY(festival_mid_autumn, "Månfestivalen", "中秋節", "Mid-Autumn Festival")
COPY(festival_chung_yeung, "Chung Yeung-festivalen", "重陽節", "Chung Yeung Festival")
COPY(festival_winter_solstice, "Vintersolståndet", "冬至", "Winter Solstice")
// Event days (REQUIREMENTS J10): Swedish days with a picture that stay working days.
COPY(event_valentines_day, "Alla hjärtans dag", "情人節", "Valentine's Day")
COPY(event_shrove_tuesday, "Fettisdagen", "懺悔星期二", "Fat Tuesday")
COPY(event_walpurgis_night, "Valborg", "沃普爾吉斯之夜", "Walpurgis Night")
COPY(event_mothers_day, "Mors dag", "母親節", "Mother's Day")
COPY(event_cinnamon_bun_day, "Kanelbullens dag", "肉桂卷日", "Cinnamon Bun Day")
COPY(event_halloween, "Halloween", "萬聖節", "Halloween")
COPY(event_fathers_day, "Fars dag", "父親節", "Father's Day")
COPY(event_first_advent, "Första advent", "將臨期第一主日", "First Sunday of Advent")
COPY(event_lucia, "Lucia", "聖露西亞節", "St. Lucia's Day")
// Birthdays (REQUIREMENTS BD). {0} in birthday_of is the name in the possessive (copy::to_possessive: "Annas",
// "Jonas"; Chinese the name as it is). Two on one day: the names only (names_of_two), the cake art says birthday.
COPY(birthdays, "Födelsedagar", "生日", "Birthdays")
COPY(birthday, "Födelsedag", "生日", "Birthday")
COPY(my_birthday, "Min födelsedag", "我的生日", "My birthday")
COPY(happy_birthday, "Grattis på födelsedagen!", "生日快樂！", "Happy birthday!")
// The user's own birthday with a name (owner 2026-12-10; the words a ruling): {0} the name as typed.
COPY(happy_birthday_named, "Grattis på födelsedagen, {0}!", "{0}，生日快樂！", "Happy birthday, {0}!")
COPY(birthday_of, "{0} födelsedag", "{0} 生日", "{0} birthday")
COPY(names_of_two, "{0} och {1}", "{0} 和 {1}", "{0} and {1}")
// A birthday on a day with its own picture (BD7): the combined picture's title, the birthday's words first, then the
// day's name ("Annas födelsedag · Lucia").
COPY(birthday_and_day, "{0} · {1}", "{0} · {1}", "{0} · {1}")
COPY(add_birthday, "Lägg till födelsedag", "新增生日", "Add birthday")
COPY(name, "Namn", "名字", "Name")
COPY(delete_birthday, "Ta bort", "刪除", "Delete")
COPY(continue_button, "Fortsätt", "繼續", "Continue")
COPY(language_swedish, "Svenska", "Svenska", "Svenska")
COPY(language_cantonese, "廣東話", "廣東話", "廣東話")
// English in its own words in every language (H4, owner 2026-12-14).
COPY(language_english, "English", "English", "English")
COPY(language_pair, "{0} + {1}", "{0} + {1}", "{0} + {1}")
COPY(language_footer, "Med två språk står det första överst.", "顯示兩種語言時，第一種在上方。", "With two languages, the first is shown on top.")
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
// The inline error under the password field (the network's name is the nav title).
COPY(wifi_couldnt_join, "Kunde inte ansluta", "無法加入", "Couldn't join")
// The enterprise network's title, before any try: {0} the network.
COPY(wifi_cant_join, "Kan inte ansluta till {0}", "無法連接「{0}」", "Can't join {0}")
// A join that ended in a wrong password, no answer or no time left (the page's title is wifi_cant_join).
COPY(wifi_cant_join_detail, "Check the password and that the router is on, then try again.", "Check the password and that the router is on, then try again.", "Check the password and that the router is on, then try again.")
// The same title when no network name is known.
COPY(wifi_cant_join_unnamed, "Can't join the network", "Can't join the network", "Can't join the network")
COPY(wifi_none_found, "Inga nätverk hittades", "找不到網絡", "No networks found")
COPY(wifi_enterprise_detail, "Nätverket kräver användarnamn och lösenord, som skärmen inte kan använda.", "此網絡需要用戶名稱及密碼，螢幕無法使用。", "This network needs a username and password, which the screen can't use.")
COPY(stops_not_found, "Inga hållplatser hittades", "找不到車站", "No stops found")
COPY(lines_not_found, "Inga linjer hittades", "找不到路線", "No lines found")
// The notice's second line while no refresh has succeeded yet (offline); online there is no notice at all.
COPY(no_data_yet_detail, "Avgångarna visas när skärmen når SL", "連接 SL 後會顯示班次", "Departures appear once the screen reaches SL")
COPY(no_commutes, "Inga resvägar", "沒有上班路線", "No commutes")
// The day-off preview's date line before the commute window: "Idag · onsdag 2 december".
COPY(today, "Idag", "今天", "Today")
COPY(safe_start, "Skärmen startade om flera gånger", "螢幕多次重新啟動", "The screen restarted several times")
COPY(safe_start_detail, "Dina inställningar är sparade.", "你的設定已保存。", "Your settings are saved.")
COPY(try_again, "Försök igen", "再試一次", "Try again")
COPY(save_failed, "Det gick inte att spara", "未能儲存", "Couldn't save")
COPY(ok, "OK", "確定", "OK")
COPY(choose_other_stop, "Välj en annan plats", "選擇其他地點", "Choose another place")
COPY(safe_start_retry, "Starta igen", "重新啟動", "Start again")
COPY(choose_network, "Välj nätverk", "選擇網絡", "Choose network")
COPY(connected_to, "Ansluten till {0}", "已連接「{0}」", "Connected to {0}")
COPY(clock_waiting_detail, "Klockan ställs automatiskt. Det tar några sekunder.", "時間會自動設定，只需幾秒。", "The clock is set automatically. It takes a few seconds.")
// Setup's clock step 60 s after the join with the clock still unknown (GLOSSARY "No internet"); "Välj nätverk" under it.
COPY(no_internet, "Skärmen når inte internet", "螢幕無法連接互聯網", "The screen can't reach the internet")
COPY(no_internet_detail, "Kontrollera att nätverket har internet.", "請檢查網絡是否可以上網。", "Check that the network has internet access.")
// Setup over a newer firmware's settings (GLOSSARY "Newer settings"): shown in both languages, no button.
COPY(newer_settings, "Inställningarna kommer från en nyare version av skärmen.", "設定來自較新版本的螢幕。", "These settings come from a newer version of the screen.")
COPY(newer_settings_detail, "Uppdatera skärmen för att använda den.", "請更新螢幕後再使用。", "Update the screen to use them.")
COPY(first_stop_question, "Var kliver du på?", "你在哪個車站上車？", "Where do you get on?")
COPY(last_stop_question, "Var kliver du av?", "你在哪個車站下車？", "Where do you get off?")
COPY(pick_lines_prompt, "Vilka linjer åker du med härifrån?", "你會在這裏搭乘哪些路線？", "Which lines do you take from here?")
COPY(walk_time_prompt, "Hur många minuter går du hemifrån till {0}?", "由家步行到 {0} 需要多少分鐘？", "How many minutes' walk is it from home to {0}?")
COPY(walk_from_last_stop_prompt, "Hur många minuter går du från {0} till jobbet?", "由 {0} 步行到公司需要多少分鐘？", "How many minutes' walk is it from {0} to work?")
COPY(minutes_unit, "min", "分鐘", "min")
// Setup finds a commute's lines from SL's trips (owner 2026-12-07): the spinner's line while they load, and the
// message when SL has no trip between the two stops ("Försök igen" and "Tillbaka" under it).
COPY(finding_routes, "Söker resor…", "正在搜尋行程…", "Finding trips…")
COPY(routes_not_found, "SL har inga resor mellan {0} och {1}", "SL 沒有由 {0} 到 {1} 的行程", "SL has no trips between {0} and {1}")
// A commute's Linjer page in settings: the lines were found, the user may switch one off.
// The optional preferred transfers page (GLOSSARY "Preferred transfer", "Route option"): a check per route option,
// none checked by default; the checked ones come first on the commute tab, nothing is hidden.
COPY(preferred_transfers, "Föredragna byten", "首選轉乘", "Preferred transfers")
COPY(preferred_transfers_prompt, "Bocka för de byten du helst gör. De visas först.", "剔選你較喜歡的轉乘，它們會排在最前。", "Check the transfers you prefer. They're shown first.")
// A route option's row: {0} the first line's vehicle type, {1} its number, {2} the next line's vehicle type in the
// running text (vehicle_*_in_text), {3} its number, {4} the stop (SL text): "Tunnelbana 17, byt till buss 4 vid
// Gullmarsplan".
COPY(route_option, "{0} {1}, byt till {2} {3} vid {4}", "{0} {1}，於 {4} 轉乘{2} {3}", "{0} {1}, change to {2} {3} at {4}")
COPY(vehicle_subway_in_text, "tunnelbana", "地鐵", "subway")
COPY(vehicle_bus_in_text, "buss", "巴士", "bus")
COPY(vehicle_commuter_train_in_text, "pendeltåg", "通勤火車", "commuter train")
COPY(vehicle_local_train_in_text, "lokalbana", "地區鐵路", "local train")
COPY(vehicle_tram_in_text, "spårvagn", "電車", "tram")
COPY(vehicle_boat_in_text, "båt", "渡輪", "boat")
// The Föredragna byten row's value in settings with none checked.
COPY(no_preference, "Inget särskilt", "沒有偏好", "No preference")
COPY(same_weekdays, "Samma tid måndag–fredag", "星期一至五同一時間", "Same time Monday–Friday")
COPY(weekdays, "Måndag–fredag", "星期一至五", "Monday–Friday")
COPY(weekday_monday, "Måndag", "星期一", "Monday")
COPY(weekday_tuesday, "Tisdag", "星期二", "Tuesday")
COPY(weekday_wednesday, "Onsdag", "星期三", "Wednesday")
COPY(weekday_thursday, "Torsdag", "星期四", "Thursday")
COPY(weekday_friday, "Fredag", "星期五", "Friday")
COPY(weekday_saturday, "Lördag", "星期六", "Saturday")
COPY(weekday_sunday, "Söndag", "星期日", "Sunday")
COPY(arrive_at, "Framme {0}", "{0} 到達", "Arrive by {0}")
// Resväg's section headers on a Framme day (owner 2026-12-14; GLOSSARY "Section header"): above the cards in by the
// target (at its minute is in time), then above those in after it; {0} the target's time. "I tid" says plainly that
// you make it ("Framme senast" read as "you'll arrive at 9").
COPY(section_on_time, "Du kommer i tid", "你趕得及", "You'll be on time")
COPY(section_late, "Du kommer för sent", "你趕不及", "You'll be late")
COPY(red_days, "Helgdagar", "公眾假期", "Public holidays")
COPY(setup_done_title, "Allt är klart", "設定完成", "All set")
COPY(setup_done_detail, "Varje morgon visar skärmen när du ska gå hemifrån.", "每天早上，螢幕會顯示你應該何時出門。", "Every morning, the screen shows when to leave home.")
COPY(get_started, "Kom igång", "開始使用", "Get started")
COPY(commutes, "Resvägar", "上班路線", "Commutes")
COPY(vehicle_types, "Färdmedel", "交通工具", "Transport types")
COPY(vehicle_types_footer, "Sökningen och skärmen visar bara de färdmedel som är på.", "搜尋及螢幕只會顯示已開啟的交通工具。", "Search and the screen only show the transport types that are on.")
COPY(pause, "Paus", "暫停", "Pause")
// Settings › Resvägar › "Visa nästa resdag" (owner 2026-12-14; GLOSSARY "Resdag", "Evening switch"): how long after
// the day's departure Resväg shows the next resdag's plan (never "work": the app may be used for other trips; "nästa
// resa" could read as the next commute in the list); its choice page's footer; the last choice, today's departures
// until midnight (UX review: "Aldrig" was false, the next day takes over at midnight anyway).
COPY(show_next_day, "Visa nästa resdag", "顯示下個行程日", "Show next trip day")
COPY(show_next_day_footer, "Räknas från dagens avgång. Sedan visar Resväg nästa resdag.", "由今天的班次開出時起計，之後會顯示下個行程日。", "Counted from today's departure. After that, Commute shows the next trip day.")
COPY(at_midnight, "Vid midnatt", "午夜", "At midnight")
COPY(off, "Av", "關閉", "Off")
COPY(add_commute, "Lägg till resväg", "加入上班路線", "Add commute")
// The big countdown's notice when SL's text is cut: opens the notice sheet with the whole text (GLOSSARY "Notice sheet").
COPY(view_details, "Visa detaljer", "查看詳情", "View details")
// The big countdown's warning panel with more than two warnings: the number of those not listed (owner 2026-12-07).
COPY(view_more_warnings, "Visa {0} till", "再看 {0} 則", "View {0} more")
// The phone page's footer at the commute limit (commute::kMaxCommutes).
COPY(commutes_at_limit, "Du kan spara {0} resvägar", "最多可儲存 {0} 條上班路線", "You can save {0} commutes")
COPY(late_departures_shown, "Sena avgångar", "遲到班次", "Late departures")
// Section headers (owner 2026-12-13, iOS-style grey): Settings › Resvägar's "Resvägar" (commutes) and "Schema";
// Settings › Tidtabell's "Hållplatser".
COPY(section_schedule, "Schema", "行程", "Schedule")
COPY(section_stops, "Hållplatser", "車站", "Stops")
COPY(first_stop, "Första hållplats", "上車車站", "First stop")
COPY(last_stop, "Sista hållplats", "下車車站", "Last stop")
COPY(lines, "Linjer", "路線", "Lines")
COPY(walk_from_last_stop, "Gångtid till jobbet", "步行到公司時間", "Walking time to work")
COPY(delete_commute, "Ta bort resväg", "刪除上班路線", "Delete commute")
// Task 38 9c–10b (Settings › Resvägar)
COPY(walk_to_stop, "Gångtid till {0}", "步行到 {0} 時間", "Walking time to {0}")
COPY(walk_as_sl, "Som SL", "按 SL", "Same as SL")
COPY(find_lines_again, "Sök resvägar igen", "重新搜尋路線", "Find routes again")
COPY(pause_commutes, "Pausa resvägar", "暫停上班路線", "Pause commutes")
// Row descriptions: one plain-language line under a settings or setup row whose title does not say what it does.
COPY(late_departures_description, "Avgångar efter din tid, ifall du blir sen", "你出門時間之後的班次，以防遲出門", "Departures after your time, in case you're late")
COPY(pause_description, "Visa ingen nedräkning under semester eller sjukdagar", "放假或病假期間不顯示倒數", "Hide the countdown during holidays or sick days")
COPY(auto_dim_description, "Skärmen blir mörkare när ingen rör den", "無人觸碰時螢幕會變暗", "The screen dims when no one touches it")
COPY(sleep_schedule_footer, "Ett tryck väcker skärmen i 30 s. Under resan är skärmen alltid på.", "輕觸可喚醒螢幕 30 秒。出行時段螢幕保持開啟。", "A tap wakes the screen for 30 s. During your commute the screen is always on.")
COPY(sleep_schedule_description, "Skärmen släcks på natten", "夜間關閉螢幕", "The screen turns off at night")
COPY(night_shift_description, "Varmare färger på kvällen", "晚上使用較暖的顏色", "Warmer colors in the evening")
COPY(colour_adjustment_description, "Skärmens värme och färgton", "螢幕的色溫及色調", "The screen's warmth and tint")
COPY(pause_footer, "Resvägarna visas igen {0}.", "上班路線會於 {0} 再次顯示。", "Commutes show again on {0}.")
COPY(colour_adjustment, "Färgjustering", "色彩調整", "Color adjustment")
COPY(recommended, "Rekommenderad", "建議設定", "Recommended")
COPY(rotation, "Rotation", "旋轉", "Rotation")
COPY(custom, "Anpassad", "自訂", "Custom")
COPY(rotation_normal, "Normal", "正常", "Normal")
COPY(rotation_clockwise, "Medurs", "順時針", "Clockwise")
COPY(rotation_upside_down, "Upp och ner", "倒轉", "Upside down")
COPY(rotation_counterclockwise, "Moturs", "逆時針", "Counterclockwise")
COPY(start_over_question, "Börja om?", "重新開始？", "Start over?")
COPY(start_over_message, "Resvägar, tidtabellens hållplatser och veckoschema raderas. Wi-Fi, språk och födelsedagar sparas.", "上班路線、時間表的車站及每週行程會被刪除，Wi-Fi、語言及生日會保留。", "Commutes, the stops in Schedule and the weekly schedule will be deleted. Wi-Fi, language and birthdays are kept.")
// Display pages, the F2/F6 choices, the Wi-Fi network page, favourites list and detail (Task 16).
COPY(never, "Aldrig", "永不", "Never")
COPY(after_value, "Efter {0}", "{0}後", "After {0}")
COPY(dim_idle, "Tid utan beröring", "無觸碰時間", "Idle time")
COPY(dim_level, "Dämpa med", "調暗", "Dim by")
COPY(dim_lowest, "Till lägsta", "至最低", "To minimum")
COPY(dim_sleep_hours_only, "Bara under vilotiden", "只在睡眠時間", "Only during sleep hours")
COPY(from, "Från", "開始", "From")
COPY(to, "Till", "結束", "To")
COPY(scheduled, "Schemalagd", "已排程", "Scheduled")
COPY(sunset_to_sunrise, "Solnedgång till soluppgång", "日落至日出", "Sunset to sunrise")
COPY(colour_temperature, "Färgtemperatur", "色溫", "Color temperature")
COPY(warmth, "Värme", "暖度", "Warmth")
COPY(tint, "Färgton", "色調", "Tint")
COPY(forget_network, "Glöm detta nätverk", "忘記此網絡", "Forget this network")
COPY(forget_network_question, "Glömma ”{0}”?", "要忘記「{0}」嗎？", "Forget \"{0}\"?")
COPY(forget_network_message, "Skärmen kopplar från och avgångarna slutar uppdateras.", "螢幕會中斷連接，班次不再更新。", "The screen will disconnect and departures will stop updating.")
COPY(delete_commute_question, "Ta bort resväg?", "刪除上班路線？", "Delete commute?")
COPY(delete_favourite_question, "Ta bort hållplats?", "刪除車站？", "Delete stop?")
COPY(delete_birthday_question, "Ta bort födelsedag?", "刪除生日？", "Delete birthday?")
COPY(delete_message, "Det går inte att ångra.", "此操作無法還原。", "This can't be undone.")
// The phone page's label before its date field: the last paused day, included (the device's row says resumes_on).
COPY(paused_value, "t.o.m. {0}", "至 {0}", "until {0}")
COPY(no_walk_time, "Ingen gångtid", "沒有步行時間", "No walk time")
COPY(favourite, "Hållplats", "車站", "Stop")
COPY(delete_favourite, "Ta bort hållplats", "刪除車站", "Delete stop")
COPY(seconds_value, "{0} s", "{0} 秒", "{0} s")
COPY(minutes_value, "{0} min", "{0} 分鐘", "{0} min")
COPY(hours_value, "{0} h", "{0} 小時", "{0} h")
COPY(percent_value, "{0} %", "{0}%", "{0}%")
COPY(degrees_value, "{0}°", "{0}°", "{0}°")
COPY(no_late_departures, "Inga", "無", "None")
COPY(sleep_hours_footer, "Vilotid {0}", "睡眠時間 {0}", "Sleep hours: {0}")
COPY(use_recommended, "Använd rekommenderad", "使用建議設定", "Use recommended")
// Under a favourite's lines (its page in settings): the last line on can't be switched off (GLOSSARY "Favourite").
COPY(favourite_needs_line, "En hållplats behöver minst en linje.", "車站最少要有一條路線。", "A stop needs at least one line.")
COPY(favourites_at_limit, "Du kan spara högst {0} hållplatser", "最多可儲存 {0} 個車站", "You can save up to {0} stops")
// The phone setup page (C13): the stop search's row and settings' row that open the QR screen, and its title; under the
// code what to do and which network the phone must be on (the network the Wi-Fi row shows). The phone page, once its
// setup token has expired or the display can't be reached: where to get a new code, and the same-Wi-Fi line.
COPY(phone_setup, "Ställ in med telefonen", "用手機設定", "Set up with your phone")
COPY(phone_setup_detail, "Skanna koden med telefonens kamera.", "用手機相機掃描二維碼。", "Scan the code with your phone's camera.")
COPY(phone_setup_network, "Telefonen ska vara på Wi-Fi-nätverket {0}.", "手機須連接 Wi-Fi 網絡「{0}」。", "Your phone must be on the Wi-Fi network {0}.")
COPY(phone_setup_same_wifi, "Telefonen ska vara på samma Wi-Fi.", "手機須連接同一個 Wi-Fi。", "Your phone must be on the same Wi-Fi.")
COPY(phone_setup_expired, "Koden har gått ut. Öppna ”Ställ in med telefonen” på skärmen och skanna igen.", "二維碼已過期。請在螢幕上打開「用手機設定」再掃描。", "The code has expired. Open \"Set up with your phone\" on the screen and scan again.")
COPY(data_attribution, "Avgångar från SL och Trafiklab", "班次資料來自 SL 及 Trafiklab", "Departures from SL and Trafiklab")
// Task 38, Resväg to a place (proposed 2026-12-10, fix round 1; GLOSSARY "Resväg to a place"): the place search's field
// labels (kept at the field's left while typing) and hint, its empty state; a place with its area ({0} the name, {1}
// the area, SL text) where the name is ambiguous; the destination header, the route list's heading ({0} the place with
// its area; retired on the card); the route list's prompt, a route's door-to-door time ({0} minutes) and the note of a
// chosen route SL no longer finds (G5).
COPY(place_from, "Från", "起點", "From")
COPY(place_to, "Till", "目的地", "To")
COPY(place_search_hint, "Adress, plats eller hållplats", "地址、地點或車站", "Address, place or stop")
COPY(place_search_none, "Inga platser hittades", "找不到地點", "No places found")
COPY(place_with_area, "{0}, {1}", "{0}（{1}）", "{0}, {1}")
COPY(destination_header, "Till {0}", "前往 {0}", "To {0}")
COPY(routes_prompt, "Välj resvägarna du vill se.", "選擇要顯示的路線。", "Choose the routes you want to see.")
COPY(routes_over_limit, "Du kan ha högst 4 resvägar. Avmarkera {0}.", "最多只可有 4 條路線。請取消剔選 {0} 條。", "You can have up to 4 routes. Uncheck {0}.")
// Within the card limit, past the first-stop limit (commute::kFirstStopLimit, owner 2026-12-13).
COPY(routes_over_stop_limit, "Du kan ha resvägar från högst 3 hållplatser. Avmarkera resvägarna från {0} av dem.", "路線最多只可由 3 個車站出發。請取消剔選其中 {0} 個車站的路線。", "You can have routes from up to 3 stops. Uncheck the routes from {0} of them.")
// The same, when the other commutes already start from 3 first stops and no ticked route starts from one of them: no
// untick here fits, so the block itself (review feedback-batch Minor 3; app::is_first_stop_room_taken).
COPY(routes_stop_limit_taken, "Du kan ha resvägar från högst 3 hållplatser. Dina andra resvägar startar redan från 3.", "路線最多只可由 3 個車站出發。其他路線已由 3 個車站出發。", "You can have routes from up to 3 stops. Your other routes already start from 3.")
COPY(door_to_door_time, "Restid {0} min", "全程 {0} 分鐘", "Travel time {0} min")
COPY(route_not_found_again, "SL hittar inte resvägen längre", "SL 已找不到這條路線", "SL no longer finds this route")
// The day header over a day off's planned cards (owner 2026-12-13; A24, GLOSSARY "Day header"): {0} the date as the
// status bar writes it ("Mån, 7 Dec", "12月7日 週一", the status bar's short date); when that day is tomorrow, "imorgon", a comma and the same.
COPY(next_trip_day, "Nästa resa {0}", "下次行程：{0}", "Next trip {0}")
COPY(next_trip_tomorrow, "Nästa resa imorgon, {0}", "下次行程：明天，{0}", "Next trip tomorrow, {0}")
// The big countdown's bottom line, red, when the trip arrives later than the timetable (owner 2026-12-13; GLOSSARY
// "Late arrival"): a delay, a missed change, a hand-over or a cancelled connection said by its net result ({0} the
// live end time less the planned one in whole minutes, {1} the live end time). Replaces delayed_missed_transfer,
// missed_transfer_handover and missed_transfer_short.
COPY(late_arrival, "Försenad {0} min, framme {1}", "延誤 {0} 分鐘，{1} 到達", "Delayed {0} min, arrives {1}")
// Task 38 batch C (owner 2026-12-13; GLOSSARY "Red day line"): the Resväg tab's red line under the date on a red day,
// which keeps its live cards.
COPY(red_day_line, "Röd dag", "公眾假期", "Public holiday")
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
// The weather row (a variant, owner 2026-12-13; GLOSSARY "Weather row", "Weather condition"): SMHI's 27 weather
// symbols in their order (symbol_code 1-27), SMHI's own Swedish without "Måttlig" (the plain one is the default), Hong
// Kong Observatory's words in Chinese. A long name is cut with "…" on the row; the icon and the temperature never are.
COPY(weather_clear, "Klart", "天晴", "Clear")
COPY(weather_nearly_clear, "Lätt molnighet", "大致天晴", "Mostly clear")
COPY(weather_half_clear, "Halvklart", "間中有雲", "Partly cloudy")
COPY(weather_cloudy, "Molnigt", "多雲", "Cloudy")
COPY(weather_very_cloudy, "Mycket moln", "雲量甚多", "Very cloudy")
COPY(weather_overcast, "Mulet", "密雲", "Overcast")
COPY(weather_fog, "Dimma", "有霧", "Fog")
COPY(weather_light_rain_showers, "Lätta regnskurar", "零星驟雨", "Light rain showers")
COPY(weather_rain_showers, "Regnskurar", "驟雨", "Rain showers")
COPY(weather_heavy_rain_showers, "Kraftiga regnskurar", "大驟雨", "Heavy rain showers")
COPY(weather_thunder_showers, "Åskskurar", "雷陣雨", "Thunderstorms")
COPY(weather_light_sleet_showers, "Lätta byar av regn och snö", "零星陣雨夾雪", "Light sleet showers")
COPY(weather_sleet_showers, "Byar av regn och snö", "陣雨夾雪", "Sleet showers")
COPY(weather_heavy_sleet_showers, "Kraftiga byar av regn och snö", "大陣雨夾雪", "Heavy sleet showers")
COPY(weather_light_snow_showers, "Lätta snöbyar", "零星陣雪", "Light snow showers")
COPY(weather_snow_showers, "Snöbyar", "陣雪", "Snow showers")
COPY(weather_heavy_snow_showers, "Kraftiga snöbyar", "大陣雪", "Heavy snow showers")
COPY(weather_light_rain, "Lätt regn", "微雨", "Light rain")
COPY(weather_rain, "Regn", "有雨", "Rain")
COPY(weather_heavy_rain, "Kraftigt regn", "大雨", "Heavy rain")
COPY(weather_thunder, "Åska", "雷暴", "Thunder")
COPY(weather_light_sleet, "Lätt snöblandat regn", "微雨夾雪", "Light sleet")
COPY(weather_sleet, "Snöblandat regn", "雨夾雪", "Sleet")
COPY(weather_heavy_sleet, "Kraftigt snöblandat regn", "大雨夾雪", "Heavy sleet")
COPY(weather_light_snowfall, "Lätt snöfall", "小雪", "Light snow")
COPY(weather_snowfall, "Snöfall", "下雪", "Snow")
COPY(weather_heavy_snowfall, "Kraftigt snöfall", "大雪", "Heavy snow")
// The temperature, always whole degrees Celsius ({0} with a real minus sign, "−3"; never "−0").
COPY(temperature_celsius, "{0}°C", "{0}°C", "{0}°C")
// No forecast covers the coming hour (GLOSSARY "Unknown weather"): quiet, never an alarm.
COPY(weather_unknown, "Väder saknas", "暫無天氣資料", "Weather unavailable")
// The forecast line (owner 2026-12-14; GLOSSARY "Weather level"): weather_line {0} the level's word, {1} its time
// (weather_line_times: "14:00–17:00"; weather_line_until: the level's hours going on now, "till 17:00"). No umbrella
// advice (owner 2026-12-14). The words in levels 1-3: SMHI's own symbol for rain and snow (light, moderate, heavy; sleet
// "snöblandat regn", thunder "Åska"), the average wind for wind (SMHI's land scale). zh_hk: the Hong Kong
// Observatory's terms and the condition names' own words (微雨, 有雨, 大雨, 雷暴, 小雪, 下雪, 大雪; wind 強風 Beaufort
// 6-7, 烈風 8-9, 暴風 10; UX review 2026-12-14).
COPY(weather_line, "{0} {1}", "{1} {0}", "{0} {1}")
COPY(weather_line_times, "{0}–{1}", "{0}–{1}", "{0}–{1}")
// The spell already going on (UX review 2026-12-14: no start that is over).
COPY(weather_line_until, "till {0}", "現在至{0}", "until {0}")
// zh_hk: a full-width comma, not the Latin " · " (UX review 2026-12-14).
COPY(weather_line_more, "{0} · {1}", "{0}，{1}", "{0} · {1}")
COPY(weather_rain_1, "Lätt regn", "微雨", "Light rain")
COPY(weather_rain_2, "Måttligt regn", "有雨", "Moderate rain")
COPY(weather_rain_3, "Kraftigt regn", "大雨", "Heavy rain")
COPY(weather_sleet_1, "Lätt snöblandat regn", "微雨夾雪", "Light sleet")
COPY(weather_sleet_2, "Måttligt snöblandat regn", "雨夾雪", "Moderate sleet")
COPY(weather_sleet_3, "Kraftigt snöblandat regn", "大雨夾雪", "Heavy sleet")
COPY(weather_snow_1, "Lätt snöfall", "小雪", "Light snow")
COPY(weather_snow_2, "Måttligt snöfall", "下雪", "Moderate snow")
COPY(weather_snow_3, "Kraftigt snöfall", "大雪", "Heavy snow")
COPY(weather_wind_1, "Blåsigt", "強風", "Windy")
COPY(weather_wind_2, "Hård vind", "烈風", "Strong wind")
COPY(weather_wind_3, "Storm", "暴風", "Storm")
// SMHI's warning on the weather card and in its dialog (GLOSSARY "Weather warning"): the level's words, then SMHI's
// event as SMHI sends it ({0}: "Mycket kraftig vind"; SMHI text, never translated).
COPY(weather_warning_yellow, "Gul varning · {0}", "黃色警告 · {0}", "Yellow warning · {0}")
COPY(weather_warning_orange, "Orange varning · {0}", "橙色警告 · {0}", "Orange warning · {0}")
COPY(weather_warning_red, "Röd varning · {0}", "紅色警告 · {0}", "Red warning · {0}")
// Inställningar › Väder (a variant, owner 2026-12-13; the choice list owner 2026-12-14; GLOSSARY "Weather settings"):
// the row, the page and its words.
COPY(weather, "Väder", "天氣", "Weather")
COPY(weather_for, "Väder för", "天氣地點", "Weather for")
// The weather's switch and its tabs (owner 2026-12-14: weather can be off; default Resväg only). The rows are the
// tabs' own names (tab_commute, tab_favourites); the last tab on can't be turned off (the switch "Väder" does that).
COPY(weather_show_on, "Visa på", "顯示於", "Show on")
COPY(weather_last_tab_footer, "Väder visas på minst en flik. Stäng av Väder för att dölja det.", "天氣最少要在一個分頁顯示。關閉「天氣」即可隱藏。", "Weather must show on at least one tab. To hide it, turn off Weather.")
COPY(weather_other_place, "Annan plats…", "其他地點…", "Other place…")
// The same row with no commute places above it (UX review 2026-12-14: "Annan" needs something to be other than).
COPY(weather_choose_place, "Välj plats…", "選擇地點…", "Choose place…")
COPY(weather_no_commute_footer, "Du har ingen resväg än, så inget väder visas förrän du väljer en plats.", "你仍未有上班路線，選擇地點後才會顯示天氣。", "You don't have a commute yet, so no weather is shown until you choose a place.")
COPY(weather_place, "Plats", "地點", "Place")
COPY(weather_no_place, "Ingen plats", "未有地點", "None")
// SMHI's open data is CC BY 4.0: the credit, quiet, at the end of Inställningar › Väder.
COPY(weather_source, "Väderdata: SMHI", "天氣資料：SMHI", "Weather data: SMHI")
COPY(tab_home, "HOME", "HOME", "HOME")
COPY(tab_routines, "ROUTINES", "ROUTINES", "ROUTINES")
COPY(tab_stats, "STATS", "STATS", "STATS")
COPY(tab_music, "MUSIC", "MUSIC", "MUSIC")
COPY(tab_settings, "SETTINGS", "SETTINGS", "SETTINGS")
COPY(boot_heading, "SIBYL SYSTEM OS", "SIBYL SYSTEM OS", "SIBYL SYSTEM OS")
