local password = "hello123"
local saved_pw = load_kv("password")
if saved_pw ~= "" then password = saved_pw end

local accent = 0x0038BDF8
local bg_top = 0x00090D16
local bg_bot = 0x00131C31
local theme_name = "Midnight Cyan"
local saved_th = load_kv("theme")
if saved_th == "Cyber Purple" then accent = 0x00C084FC; bg_top = 0x0011091D; bg_bot = 0x0024123B; theme_name = "Cyber Purple" end
if saved_th == "Emerald Matrix" then accent = 0x0034D399; bg_top = 0x0006140E; bg_bot = 0x000D2B1E; theme_name = "Emerald Matrix" end
if saved_th == "Sunset Amber" then accent = 0x00FB923C; bg_top = 0x00180C06; bg_bot = 0x0031180B; theme_name = "Sunset Amber" end
local ss_label = "15 Seconds"
local running = 1
local active_app = "home"

-- Stored notes (5 selectable lines)
local note1 = "Welcome to jaikuOS Notes!"
local note2 = "Click any line above to select it,"
local note3 = "then click 'Edit Line' below to type."
local note4 = ""
local note5 = ""
local selected_note = 1
local note_scale = 1
local note_size_label = "Normal"
local wifi_ssid = "Not Connected"
local wifi_selected = "HomeFiber-5G"
local wifi_ip = "0.0.0.0"
local wifi_status_txt = "Disconnected"
local dock_visible = 0

function draw_topbar()
  rrect(16, 12, 768, 52, 14, 0x00111827)
  rrect(30, 29, 10, 10, 5, accent)
  text(50, 26, "jaikuOS", WHITE, 1)
  text(125, 26, theme_name, 0x0094A3B8, 1)
  text(390, 26, "Wi-Fi:", 0x0094A3B8, 1)
  text(452, 26, wifi_ssid, accent, 1)
  rrect(650, 20, 122, 36, 10, 0x00DC2626)
  text(678, 30, "Log Out", WHITE, 1)
end

function draw_dock()
  if dock_visible == 1 then
    glass(212, 526, 442, 62, 18, 0x00111827, 235)

    rrect(232, 534, 52, 46, 12, 0x00334155)
    text(250, 549, "H", WHITE, 1)

    rrect(302, 534, 52, 46, 12, 0x00000000)
    text(318, 549, ">_", accent, 1)

    rrect(372, 534, 52, 46, 12, 0x001D4ED8)
    text(389, 549, "+-", WHITE, 1)

    rrect(442, 534, 52, 46, 12, 0x00059669)
    text(463, 549, "*", WHITE, 1)

    rrect(512, 534, 52, 46, 12, 0x00D97706)
    text(533, 549, "N", WHITE, 1)

    rrect(582, 534, 52, 46, 12, 0x000284C7)
    text(603, 549, "@", WHITE, 1)
  else
    -- Subtle bottom edge pill hint when Dock is hidden
    rrect(355, 591, 90, 4, 2, 0x00475569)
  end
end

function handle_dock(ev)
  if ev == "dock_show" then dock_visible = 1 end
  if ev == "dock_hide" then dock_visible = 0 end
  if ev == "logout" then logged_in = 0; dock_visible = 0; return end
  if ev == "dock_home" then active_app = "home"; dock_visible = 0 end
  if ev == "dock_shell" then active_app = "shell"; dock_visible = 0 end
  if ev == "dock_calc" then active_app = "calc"; dock_visible = 0 end
  if ev == "dock_set" then active_app = "settings"; dock_visible = 0 end
  if ev == "dock_notes" then active_app = "notes"; dock_visible = 0 end
  if ev == "dock_web" then active_app = "web"; dock_visible = 0 end
end

function draw_login_screen()
  shell_mode(0)
  grad(0, 0, 800, 600, bg_top, bg_bot)
  glass(320, 90, 160, 160, 80, accent, 28)
  glass(185, 135, 430, 310, 20, 0x001E293B, 195)
  rrect(355, 160, 90, 5, 3, accent)
  text(292, 182, "jaikuOS", WHITE, 3)
  text(295, 240, "Welcome back. Unlock OS", 0x0094A3B8, 1)
  rrect(235, 282, 330, 42, 12, 0x001E293B)
end

function run_desktop()
  ui_ctx(0, 0)
  grad(0, 0, 800, 600, bg_top, bg_bot)
  glass(260, 140, 280, 280, 140, accent, 18)
  draw_topbar()

  text(315, 102, "jaikuOS Home", WHITE, 2)
  text(275, 138, "Click an app card or use the Dock", 0x0094A3B8, 1)

  glass(45, 190, 160, 195, 18, 0x001E293B, 210)
  rrect(95, 215, 60, 60, 16, 0x00000000)
  text(109, 237, ">_", accent, 2)
  text(102, 298, "Shell", WHITE, 1)
  text(66, 324, "Lua & Console", 0x0094A3B8, 1)

  glass(228, 190, 160, 195, 18, 0x001E293B, 210)
  rrect(278, 215, 60, 60, 16, 0x001D4ED8)
  text(292, 237, "+-", WHITE, 2)
  text(262, 298, "Calculator", WHITE, 1)
  text(260, 324, "Click & Type", 0x0094A3B8, 1)

  glass(412, 190, 160, 195, 18, 0x001E293B, 210)
  rrect(462, 215, 60, 60, 16, 0x00059669)
  text(482, 237, "*", WHITE, 2)
  text(456, 298, "Settings", WHITE, 1)
  text(432, 324, "Theme & Screen", 0x0094A3B8, 1)

  glass(595, 190, 160, 195, 18, 0x001E293B, 210)
  rrect(645, 215, 60, 60, 16, 0x00D97706)
  text(661, 237, "N", WHITE, 2)
  text(650, 298, "Notes", WHITE, 1)
  text(632, 324, "Quick Pad", 0x0094A3B8, 1)

  draw_dock()

  local ev = ""; ev = wait_click()
  if ev == "card_1" then active_app = "shell" end
  if ev == "card_2" then active_app = "calc" end
  if ev == "card_3" then active_app = "settings" end
  if ev == "card_4" then active_app = "notes" end
  handle_dock(ev)
end

function run_calculator()
  local cur_val = 0
  local stored_val = 0
  local pending_op = ""
  local fresh_entry = 1
  local calc_mode = "Standard"
  local dd_open = 0

  while active_app == "calc" do
    if logged_in == 0 then return end
    ui_ctx(1, dd_open)

    grad(0, 0, 800, 600, bg_top, bg_bot)
    draw_topbar()
    glass(185, 86, 430, 422, 20, 0x001E293B, 220)
    text(215, 118, "Calculator", WHITE, 2)

    rrect(415, 114, 175, 32, 8, 0x00334155)
    text(428, 122, calc_mode, WHITE, 1)
    text(570, 122, "v", accent, 1)

    rrect(215, 162, 370, 66, 12, 0x00090D16)
    text(235, 186, pending_op, 0x0094A3B8, 1)
    text(280, 180, str(cur_val), accent, 2)

    rrect(215, 245, 85, 50, 10, 0x00334155); text(252, 262, "7", WHITE, 1)
    rrect(310, 245, 85, 50, 10, 0x00334155); text(347, 262, "8", WHITE, 1)
    rrect(405, 245, 85, 50, 10, 0x00334155); text(442, 262, "9", WHITE, 1)
    rrect(500, 245, 85, 50, 10, 0x000284C7); text(537, 262, "/", WHITE, 1)

    rrect(215, 303, 85, 50, 10, 0x00334155); text(252, 320, "4", WHITE, 1)
    rrect(310, 303, 85, 50, 10, 0x00334155); text(347, 320, "5", WHITE, 1)
    rrect(405, 303, 85, 50, 10, 0x00334155); text(442, 320, "6", WHITE, 1)
    rrect(500, 303, 85, 50, 10, 0x000284C7); text(537, 320, "*", WHITE, 1)

    rrect(215, 361, 85, 50, 10, 0x00334155); text(252, 378, "1", WHITE, 1)
    rrect(310, 361, 85, 50, 10, 0x00334155); text(347, 378, "2", WHITE, 1)
    rrect(405, 361, 85, 50, 10, 0x00334155); text(442, 378, "3", WHITE, 1)
    rrect(500, 361, 85, 50, 10, 0x000284C7); text(537, 378, "-", WHITE, 1)

    rrect(215, 419, 85, 50, 10, 0x00DC2626); text(252, 436, "C", WHITE, 1)
    rrect(310, 419, 85, 50, 10, 0x00334155); text(347, 436, "0", WHITE, 1)
    rrect(405, 419, 85, 50, 10, 0x00059669); text(442, 436, "=", WHITE, 1)
    rrect(500, 419, 85, 50, 10, 0x000284C7); text(537, 436, "+", WHITE, 1)

    if dd_open == 1 then
      rrect(415, 146, 175, 96, 8, 0x000F172A)
      text(428, 154, "Standard", WHITE, 1)
      text(428, 186, "Square (x*x)", WHITE, 1)
      text(428, 218, "Double (x*2)", WHITE, 1)
    end

    draw_dock()

    local ev = ""; ev = wait_click()
    handle_dock(ev)

    if ev == "dd_close" then dd_open = 0 end
    if ev == "dd_calc" then
      if dd_open == 0 then dd_open = 1 else dd_open = 0 end
    end
    if ev == "cmode_std" then calc_mode = "Standard"; dd_open = 0 end
    if ev == "cmode_sqr" then calc_mode = "Square"; cur_val = cur_val * cur_val; dd_open = 0 end
    if ev == "cmode_dbl" then calc_mode = "Double"; cur_val = cur_val * 2; dd_open = 0 end

    local digit = -1
    if ev == "k_0" then digit = 0 end
    if ev == "k_1" then digit = 1 end
    if ev == "k_2" then digit = 2 end
    if ev == "k_3" then digit = 3 end
    if ev == "k_4" then digit = 4 end
    if ev == "k_5" then digit = 5 end
    if ev == "k_6" then digit = 6 end
    if ev == "k_7" then digit = 7 end
    if ev == "k_8" then digit = 8 end
    if ev == "k_9" then digit = 9 end

    if digit >= 0 then
      if fresh_entry == 1 then cur_val = digit; fresh_entry = 0
      else cur_val = cur_val * 10 + digit end
    end

    if ev == "k_C" then cur_val = 0; stored_val = 0; pending_op = ""; fresh_entry = 1 end
    if ev == "op_+" then stored_val = cur_val; pending_op = "+"; fresh_entry = 1 end
    if ev == "op_-" then stored_val = cur_val; pending_op = "-"; fresh_entry = 1 end
    if ev == "op_*" then stored_val = cur_val; pending_op = "*"; fresh_entry = 1 end
    if ev == "op_/" then stored_val = cur_val; pending_op = "/"; fresh_entry = 1 end

    if ev == "k_=" then
      if pending_op == "+" then cur_val = stored_val + cur_val end
      if pending_op == "-" then cur_val = stored_val - cur_val end
      if pending_op == "*" then cur_val = stored_val * cur_val end
      if pending_op == "/" then if cur_val ~= 0 then cur_val = stored_val / cur_val end end
      pending_op = ""
      fresh_entry = 1
    end
  end
end

function run_settings()
  local dd_mode = 0 -- 0=none, 2=theme, 3=ss, 5=wifi
  local wifi_slot = 0
  local wifi_conn = 0
  local wifi_btn_txt = "Connect"

  while active_app == "settings" do
    if logged_in == 0 then return end
    ui_ctx(2, dd_mode)

    grad(0, 0, 800, 600, bg_top, bg_bot)
    draw_topbar()
    glass(145, 86, 510, 412, 20, 0x001E293B, 220)
    text(335, 104, "Settings", WHITE, 2)

    -- Row 1: Theme Dropdown
    text(180, 162, "Desktop Theme:", WHITE, 1)
    rrect(360, 154, 260, 34, 10, 0x00334155)
    text(376, 163, theme_name, WHITE, 1)
    text(598, 163, "v", accent, 1)

    -- Row 2: Screensaver Dropdown
    text(180, 214, "Screensaver Idle:", WHITE, 1)
    rrect(360, 206, 260, 34, 10, 0x00334155)
    text(376, 215, ss_label, WHITE, 1)
    text(598, 215, "v", accent, 1)

    -- Row 3: Real Local Wi-Fi Network Dropdown
    text(180, 266, "Real Wi-Fi Net:", WHITE, 1)
    rrect(360, 258, 260, 34, 10, 0x00334155)
    wifi_sel_draw(376, 267, wifi_slot, WHITE)
    text(598, 267, "v", accent, 1)

    -- Row 4: [Scan Wi-Fi] [Connect] [Ping Gateway]
    rrect(180, 322, 135, 36, 10, 0x00334155)
    text(204, 332, "Scan Wi-Fi", WHITE, 1)

    rrect(325, 322, 145, 36, 10, 0x00059669)
    text(364, 332, wifi_btn_txt, WHITE, 1)

    rrect(480, 322, 140, 36, 10, 0x000284C7)
    text(510, 332, "Test Ping", WHITE, 1)

    -- Row 5: Password & Screensaver Preview
    rrect(180, 376, 210, 36, 10, 0x001D4ED8)
    text(215, 386, "Change Password", WHITE, 1)

    rrect(410, 376, 210, 36, 10, 0x000F766E)
    text(435, 386, "Preview Screensaver", WHITE, 1)

    -- Live Real Wi-Fi Status Bar
    wifi_stat_draw(180, 434, wifi_conn, wifi_slot)

    -- Dropdown Overlays
    if dd_mode == 2 then
      rrect(360, 188, 260, 128, 10, 0x000F172A)
      text(376, 196, "Midnight Cyan", 0x0038BDF8, 1)
      text(376, 228, "Cyber Purple", 0x00C084FC, 1)
      text(376, 260, "Emerald Matrix", 0x0034D399, 1)
      text(376, 292, "Sunset Amber", 0x00FB923C, 1)
    end

    if dd_mode == 3 then
      rrect(360, 240, 260, 128, 10, 0x000F172A)
      text(376, 248, "15 Seconds", WHITE, 1)
      text(376, 280, "30 Seconds", WHITE, 1)
      text(376, 312, "60 Seconds", WHITE, 1)
      text(376, 344, "Disabled", 0x0094A3B8, 1)
    end

    if dd_mode == 5 then
      rrect(360, 292, 260, 132, 10, 0x000F172A)
      wifi_dd_draw(376, 300)
    end

    draw_dock()

    local ev = ""; ev = wait_click()
    handle_dock(ev)

    if ev == "dd_close" then dd_mode = 0 end
    if ev == "dd_theme" then if dd_mode == 2 then dd_mode = 0 else dd_mode = 2 end end
    if ev == "dd_ss"    then if dd_mode == 3 then dd_mode = 0 else dd_mode = 3 end end
    if ev == "dd_wifi"  then if dd_mode == 5 then dd_mode = 0 else dd_mode = 5 end end

    if ev == "theme_1" then accent = 0x0038BDF8; bg_top = 0x00090D16; bg_bot = 0x00131C31; theme_name = "Midnight Cyan"; save_kv("theme", theme_name); dd_mode = 0 end
    if ev == "theme_2" then accent = 0x00C084FC; bg_top = 0x0011091D; bg_bot = 0x0024123B; theme_name = "Cyber Purple"; save_kv("theme", theme_name); dd_mode = 0 end
    if ev == "theme_3" then accent = 0x0034D399; bg_top = 0x0006140E; bg_bot = 0x000D2B1E; theme_name = "Emerald Matrix"; save_kv("theme", theme_name); dd_mode = 0 end
    if ev == "theme_4" then accent = 0x00FB923C; bg_top = 0x00180C06; bg_bot = 0x0031180B; theme_name = "Sunset Amber"; save_kv("theme", theme_name); dd_mode = 0 end

    if ev == "ss_15" then ss_label = "15 Seconds"; ss_timeout(15); dd_mode = 0 end
    if ev == "ss_30" then ss_label = "30 Seconds"; ss_timeout(30); dd_mode = 0 end
    if ev == "ss_60" then ss_label = "60 Seconds"; ss_timeout(60); dd_mode = 0 end
    if ev == "ss_0"  then ss_label = "Disabled";   ss_timeout(0);  dd_mode = 0 end

    if ev == "wifi_net_0" then wifi_slot = 0; dd_mode = 0 end
    if ev == "wifi_net_1" then wifi_slot = 1; dd_mode = 0 end
    if ev == "wifi_net_2" then wifi_slot = 2; dd_mode = 0 end
    if ev == "wifi_net_3" then wifi_slot = 3; dd_mode = 0 end

    if ev == "wifi_scan" then
      dd_mode = 0
      rrect(175, 428, 450, 26, 6, 0x001E293B)
      text(180, 434, "Scanning real Wi-Fi routers nearby...", YELLOW, 1)
      wifi_scan()
      dd_mode = 5
    end

    if ev == "wifi_tog" then
      dd_mode = 0
      if wifi_conn == 0 then
        shell_mode(0)
        grad(0, 0, 800, 600, bg_top, bg_bot)
        glass(185, 135, 430, 310, 20, 0x001E293B, 210)
        rrect(355, 160, 90, 5, 3, accent)
        text(275, 185, "Join Real Wi-Fi", WHITE, 2)
        wifi_sel_draw(295, 222, wifi_slot, accent)
        text(250, 252, "Enter Router Password (or Enter if Open):", 0x0094A3B8, 1)
        rrect(235, 282, 330, 42, 12, 0x001E293B)
        local wp = mask_input()

        rrect(250, 348, 300, 34, 10, 0x001E3A8A)
        text(272, 357, "Authenticating with Router...", YELLOW, 1)
        local ok = wifi_join(wifi_slot, wp)
        if ok == 1 then
          wifi_conn = 1
          wifi_ssid = "Wi-Fi Online"
          wifi_btn_txt = "Disconnect"
        end
      else
        net_connect(0)
        wifi_conn = 0
        wifi_ssid = "Not Connected"
        wifi_btn_txt = "Connect"
      end
    end

    if ev == "wifi_test" then
      dd_mode = 0
      local rtt = net_ping()
      rrect(175, 428, 450, 26, 6, 0x001E293B)
      if rtt >= 0 then
        text(180, 434, "Real Ping Reply (ms): ", GREEN, 1)
        text(380, 434, str(rtt), GREEN, 1)
      else
        text(180, 434, "Ping Failed: Connect Wi-Fi first!", 0x00F87171, 1)
      end
      wait(1100)
    end

    if ev == "btn_prev" then dd_mode = 0; screensaver() end

    if ev == "btn_pass" then
      dd_mode = 0
      shell_mode(0)
      grad(0, 0, 800, 600, bg_top, bg_bot)
      glass(185, 135, 430, 310, 20, 0x001E293B, 210)
      rrect(355, 160, 90, 5, 3, accent)
      text(268, 185, "Change Password", WHITE, 2)
      text(275, 240, "Enter new password below", 0x0094A3B8, 1)
      rrect(235, 282, 330, 42, 12, 0x001E293B)
      local np = mask_input()
      if np ~= "" then
        password = np; save_kv("password", password)
        rrect(275, 348, 250, 34, 10, 0x0014532D)
        text(322, 357, "Password Updated", 0x004ADE80, 1)
      else
        rrect(275, 348, 250, 34, 10, 0x007F1D1D)
        text(325, 357, "Cancelled (Empty)", 0x00F87171, 1)
      end
      wait(800)
    end
  end
end

function run_notes()
  local mode = "list"
  local ed_scale = 1
  local ed_size_txt = "Size: Normal"

  while active_app == "notes" do
    if logged_in == 0 then return end

    if mode == "list" then
      ui_ctx(3, 0)
      grad(0, 0, 800, 600, bg_top, bg_bot)
      draw_topbar()
      glass(135, 86, 530, 405, 20, 0x001E293B, 220)
      text(335, 104, "All Notes", WHITE, 2)

      notes_list(accent)

      rrect(165, 418, 150, 38, 10, 0x00059669)
      text(192, 429, "+ New Note", WHITE, 1)

      rrect(355, 418, 130, 38, 10, 0x00334155)
      text(378, 429, "< Prev Page", WHITE, 1)

      rrect(505, 418, 140, 38, 10, 0x00334155)
      text(530, 429, "Next Page >", WHITE, 1)

      draw_dock()

      local ev = ""; ev = wait_click()
      handle_dock(ev)
      if ev == "open_note" then mode = "editor" end
    else
      ui_ctx(4, 0)
      grad(0, 0, 800, 600, bg_top, bg_bot)
      draw_topbar()
      glass(135, 82, 530, 412, 20, 0x001E293B, 220)

      rrect(155, 96, 120, 32, 8, 0x00334155)
      text(166, 104, "< All Notes", WHITE, 1)

      text(335, 102, "Note Editor", WHITE, 1)

      rrect(525, 96, 120, 32, 8, 0x00DC2626)
      text(538, 104, "Delete Note", WHITE, 1)

      rrect(155, 420, 140, 36, 8, 0x00D97706)
      text(180, 430, "Clear Text", WHITE, 1)

      rrect(505, 420, 140, 36, 8, 0x00334155)
      text(520, 430, ed_size_txt, WHITE, 1)

      draw_dock()

      local act = notes_edit(accent, ed_scale)
      handle_dock(act)

      if act == "ed_back" then mode = "list" end
      if act == "ed_del" then notes_delete(); mode = "list" end
      if act == "ed_clear" then notes_clear() end
      if act == "ed_size" then
        if ed_scale == 1 then ed_scale = 2; ed_size_txt = "Size: Large"
        else ed_scale = 1; ed_size_txt = "Size: Normal" end
      end
    end
  end
end

function run_browser()
  local cur_url = "https://duckduckgo.com"
  local saved_u = load_kv("last_url")
  if saved_u ~= "" then cur_url = saved_u end
  local dd_bm = 0
  local typing_url = 0

  while active_app == "web" do
    if logged_in == 0 then return end
    ui_ctx(6, dd_bm)

    grad(0, 0, 800, 600, bg_top, bg_bot)
    draw_topbar()

    rrect(12, 68, 42, 34, 10, 0x001E293B)
    text(28, 76, "<", WHITE, 1)

    rrect(60, 68, 42, 34, 10, 0x001E293B)
    text(76, 76, "R", accent, 1)

    rrect(108, 68, 420, 34, 10, 0x000F172A)
    text(122, 76, cur_url, WHITE, 1)

    rrect(536, 68, 144, 34, 10, 0x00334155)
    text(550, 76, "Bookmarks v", WHITE, 1)

    rrect(688, 68, 100, 34, 10, 0x000284C7)
    text(712, 76, "Chrome", WHITE, 1)

    web_draw(0, accent)

    if dd_bm == 6 then
      rrect(536, 106, 144, 128, 10, 0x000F172A)
      text(548, 114, "DuckDuckGo", accent, 1)
      text(548, 146, "nova-hub.dev", WHITE, 1)
      text(548, 178, "Hacker News", WHITE, 1)
      text(548, 210, "Wikipedia", WHITE, 1)
    end

    draw_dock()

    if typing_url == 1 then
      shell_mode(0)
      glass(175, 200, 450, 150, 18, 0x000F172A, 240)
      text(235, 224, "Search Web or Enter URL:", accent, 1)
      rrect(215, 276, 370, 42, 12, 0x001E293B)
      local txt = input()
      typing_url = 0
      if txt ~= "__WAKE__" and txt ~= "" then
        cur_url = txt
        save_kv("last_url", cur_url)
        web_fetch(cur_url)
      end
    else
      local ev = ""; ev = wait_click()
      handle_dock(ev)

      if ev == "dd_close" then dd_bm = 0 end
      if ev == "dd_bm" then if dd_bm == 6 then dd_bm = 0 else dd_bm = 6 end end
      if ev == "web_url" then typing_url = 1; dd_bm = 0 end

      if ev == "web_pop" then
        save_kv("last_url", cur_url)
        web_pop_chrome(cur_url)
      end

      local do_load = 0
      if ev == "web_rel" then do_load = 1 end
      if ev == "bm_1" then cur_url = "https://duckduckgo.com"; dd_bm = 0; do_load = 1 end
      if ev == "bm_2" then cur_url = "https://nova-hub.dev"; dd_bm = 0; do_load = 1 end
      if ev == "bm_3" then cur_url = "https://ycombinator.com"; dd_bm = 0; do_load = 1 end
      if ev == "bm_4" then cur_url = "https://wikipedia.org"; dd_bm = 0; do_load = 1 end

      if do_load == 1 then
        save_kv("last_url", cur_url)
        web_fetch(cur_url)
      end
    end
  end
end

function draw_shell_ui()
shell_mode(1)
cls(BLACK)
draw_topbar()
draw_dock()
end
function run_shell()
draw_shell_ui()
print("jaikuOS Shell ready. Type 'help', 'clear', 'home', or Lua code.")
while active_app == "shell" do
if logged_in == 0 then return end
local cmd = input()
if cmd == "WAKE" then draw_shell_ui() end
if cmd == "logout" then logged_in = 0; return end
if cmd == "dock_home" then active_app = "home"; return end
if cmd == "home" then active_app = "home"; return end
if cmd == "dock_shell" then draw_shell_ui() end
if cmd == "dock_calc" then active_app = "calc"; return end
if cmd == "calc" then active_app = "calc"; return end
if cmd == "dock_set" then active_app = "settings"; return end
if cmd == "settings" then active_app = "settings"; return end
if cmd == "dock_notes" then active_app = "notes"; return end
if cmd == "notes" then active_app = "notes"; return end
    if cmd == "dock_web" then active_app = "web"; return end
    if cmd == "web" then active_app = "web"; return end
    if cmd == "dock_wifi" then active_app = "wifi"; return end
    if cmd == "wifi" then active_app = "wifi"; return end
    if cmd == "ping" then
      local rtt = net_ping()
      if rtt < 0 then print("Ping failed: Connect Wi-Fi in Settings first.")
      else print("64 bytes from 10.0.2.2 (Host Gateway): icmp_seq=1 ttl=64 time=", rtt, "ms") end
    end
if cmd == "clear" then draw_shell_ui() end
if cmd == "help" then
print("Commands: help, clear, home, calc, settings, notes, logout, screensaver")
print("Graphics: rrect(x,y,w,h,r,color), text(x,y,str,color,scale), cls(color)")
end
if cmd ~= "WAKE" then
if cmd ~= "clear" then
if cmd ~= "help" then
if cmd ~= "dock_shell" then
eval(cmd)
end
end
end
end
end
end
while running == 1 do
logged_in = 0
while logged_in == 0 do
draw_login_screen()
local attempt = mask_input()
if attempt == password then
logged_in = 1
active_app = "home"
rrect(290, 348, 220, 34, 10, 0x0014532D)
text(335, 357, "Access Granted", 0x004ADE80, 1)
wait(350)
else
rrect(275, 348, 250, 34, 10, 0x007F1D1D)
text(318, 357, "Incorrect Password", 0x00F87171, 1)
wait(700)
end
end
while logged_in == 1 do
if active_app == "home" then run_desktop() end
if active_app == "shell" then run_shell() end
if active_app == "calc" then run_calculator() end
if active_app == "settings" then run_settings() end
if active_app == "notes" then run_notes() end
if active_app == "web" then run_browser() end
end
end
