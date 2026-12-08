#include "settings/functions.h"
#include "settings/session.h"
#include "backend/loader_backend.h"

#include <shellapi.h>
#include <cmath>
#include <cstring>

namespace
{
	enum stage : int
	{
		stage_sign_in = 0,
		stage_sign_up,
		stage_loading,
		stage_library,
		stage_working,
		stage_launched,
		stage_error,
	};

	void backdrop(ImDrawList* drawlist, const ImVec2& pos, const ImVec2& size, float rounding)
	{
		draw->rect_filled(drawlist, pos, pos + size, draw->get_clr(clr->window.background), rounding);

		draw->image_rounded(drawlist, var->window.glow_texture[0], pos, pos + var->window.glow_size, ImVec2(0, 0), ImVec2(1, 1), draw->get_clr(clr->window.glow), rounding);
		draw->image_rounded(drawlist, var->window.glow_texture[1], pos + size - var->window.glow_size, pos + size, ImVec2(0, 0), ImVec2(1, 1), draw->get_clr(clr->window.glow), rounding);
	}

	void divider(ImDrawList* drawlist, const ImVec2& pos_min, const ImVec2& pos_max, const char* label)
	{
		const float cx = (pos_min.x + pos_max.x) * 0.5f;
		const float half = var->font.inter[8]->CalcTextSizeA(var->font.inter[8]->FontSize, FLT_MAX, -1.f, label).x * 0.5f + 12.f;

		draw->rect_filled(drawlist, ImVec2(pos_min.x, pos_min.y), ImVec2(cx - half, pos_min.y + 1.f), draw->get_clr(clr->content.line));
		draw->rect_filled(drawlist, ImVec2(cx + half, pos_min.y), ImVec2(pos_max.x, pos_min.y + 1.f), draw->get_clr(clr->content.line));
		draw->text_clipped(drawlist, var->font.inter[8], ImVec2(pos_min.x, pos_min.y - 9.f), ImVec2(pos_max.x, pos_min.y + 10.f), draw->get_clr(clr->content.dim), label, NULL, NULL, ImVec2(0.5f, 0.5f));
	}

	bool link(const ImVec2& local_pos, ImFont* font, const ImVec4& col, const char* label)
	{
		gui->push_font(font);
		gui->set_cursor_pos(local_pos);
		TextColored(col, label);
		gui->pop_font();

		return IsItemClicked(ImGuiMouseButton_Left);
	}

	bool footer_link(const ImVec2& pos, float span_min, float span_max, float y, const char* text, const char* label)
	{
		const float text_w = var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, text).x;
		const float link_w = var->font.inter[4]->CalcTextSizeA(var->font.inter[4]->FontSize, FLT_MAX, -1.f, label).x;
		const float start = (span_min + span_max) * 0.5f - (text_w + 8.f + link_w) * 0.5f;

		draw->text(GetWindowDrawList(), var->font.inter[9], var->font.inter[9]->FontSize, ImVec2(pos.x + start, pos.y + y + 2.f), draw->get_clr(clr->content.description), text);

		return link(ImVec2(start + text_w + 8.f, y), var->font.inter[4], clr->accent, label);
	}

	float card_heading(ImDrawList* drawlist, const ImVec2& pos, const ImVec2& card_min, float card_w, std::string_view title, std::string_view hint)
	{
		draw->text_clipped(drawlist, var->font.inter[7], ImVec2(card_min.x, card_min.y + 30.f), ImVec2(card_min.x + card_w, card_min.y + 56.f), draw->get_clr(clr->content.text), title.data(), NULL, NULL, ImVec2(0.5f, 0.5f));
		draw->text_clipped(drawlist, var->font.inter[9], ImVec2(card_min.x, card_min.y + 62.f), ImVec2(card_min.x + card_w, card_min.y + 80.f), draw->get_clr(clr->content.description), hint.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

		return card_min.y - pos.y + 96.f;
	}

	void draw_log_lines(ImDrawList* drawlist, const ImVec2& box_min, const ImVec2& box_max, const std::vector<backend::log_entry>& logs)
	{
		gui->inset_panel(drawlist, box_min, box_max);

		const float pad_x = 12.f;
		const float pad_y = 10.f;
		const float line_h = 17.f;
		const float avail_h = (box_max.y - box_min.y) - pad_y * 2.f;
		const int max_lines = ImMax(1, (int)(avail_h / line_h));
		const int total = (int)logs.size();
		const int start = ImMax(0, total - max_lines);

		for (int i = start; i < total; ++i)
		{
			const auto& entry = logs[i];
			const float ly = box_min.y + pad_y + (i - start) * line_h;

			ImColor tag_col = clr->accent_light;
			ImColor txt_col = clr->content.description;
			if (entry.level == backend::log_level::ok)
			{
				tag_col = clr->notify.success;
				txt_col = clr->notify.success;
			}
			else if (entry.level == backend::log_level::err)
			{
				tag_col = clr->notify.error;
				txt_col = clr->notify.error;
			}
			else if (entry.level == backend::log_level::warn)
			{
				tag_col = ImColor(255, 199, 108);
				txt_col = ImColor(255, 199, 108);
			}

			char tag_buf[48];
			snprintf(tag_buf, sizeof(tag_buf), "[%s]", entry.tag.c_str());
			const float tag_w = var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, tag_buf).x;

			draw->text_clipped(drawlist, var->font.inter[9],
				ImVec2(box_min.x + pad_x, ly),
				ImVec2(box_max.x - pad_x, ly + line_h),
				draw->get_clr(tag_col), tag_buf, NULL, NULL, ImVec2(0.f, 0.5f));

			draw->text_clipped(drawlist, var->font.inter[9],
				ImVec2(box_min.x + pad_x + tag_w + 8.f, ly),
				ImVec2(box_max.x - pad_x, ly + line_h),
				draw->get_clr(txt_col), entry.text.c_str(), NULL, NULL, ImVec2(0.f, 0.5f));
		}
	}

	void try_sign_in()
	{
		if (!session::verify_account(var->gui.sign_in_login, var->gui.sign_in_password, var->gui.login, var->gui.password))
		{
			var->gui.notify_is_success = false;
			var->gui.notify_message = var->text.user_dont_found;
			var->gui.notify_condition = true;
			return;
		}

		var->gui.notify_condition = false;
		if (var->gui.remember_me)
			session::save(var->gui.sign_in_login, var->gui.sign_in_password);
		else
			session::clear();

		var->gui.user = var->gui.sign_in_login;
		backend::set_username(var->gui.user);
		var->gui.loading_timer = 0.f;
		var->gui.current_stage = stage_loading;
	}

	void try_sign_up()
	{
		std::string err;
		if (session::register_account(var->gui.sign_up_login, var->gui.sign_up_password, var->gui.sign_up_repeat_password, err))
		{
			var->gui.notify_is_success = true;
			var->gui.notify_message = var->text.reg_success;
			var->gui.notify_condition = true;
			std::strncpy(var->gui.sign_in_login, var->gui.sign_up_login, sizeof(var->gui.sign_in_login) - 1);
			var->gui.sign_in_login[sizeof(var->gui.sign_in_login) - 1] = '\0';
			std::strncpy(var->gui.sign_in_password, var->gui.sign_up_password, sizeof(var->gui.sign_in_password) - 1);
			var->gui.sign_in_password[sizeof(var->gui.sign_in_password) - 1] = '\0';
		}
		else
		{
			var->gui.notify_is_success = false;
			var->gui.notify_message = err;
			var->gui.notify_condition = true;
		}
	}
}

void c_gui::render()
{
	if (GetIO().DisplaySize.x > 0.f && GetIO().DisplaySize.y > 0.f)
		var->window.size = GetIO().DisplaySize;

	const backend::status_snapshot snap = backend::snapshot();

	gui->set_next_window_pos(ImVec2(0, 0));
	gui->set_next_window_size(var->window.size);
	gui->begin(var->window.name, nullptr, var->window.flags);
	{
		const ImVec2 pos = GetWindowPos();
		const ImVec2 size = GetWindowSize();
		ImDrawList* drawlist = GetWindowDrawList();
		ImGuiStyle* style = &GetStyle();

		{
			style->WindowPadding = var->window.padding;
			style->ItemSpacing = var->window.spacing;
			style->WindowBorderSize = var->window.border_size;
			style->WindowShadowSize = var->window.shadow_size;
			style->WindowRounding = var->window.rounding;
		}

		const float title_h = elements->title.height;
		const float title_pad = elements->title.padding;

		backdrop(drawlist, pos, size, style->WindowRounding);

		// Title bar
		{
			const float logo = elements->title.logo;
			const ImVec2 logo_min = pos + ImVec2(title_pad, (title_h - logo) * 0.5f);

			if (var->window.logo_texture)
				draw->image_rounded(drawlist, var->window.logo_texture, logo_min, logo_min + ImVec2(logo, logo), ImVec2(0, 0), ImVec2(1, 1), draw->get_clr({ 1.f, 1.f, 1.f, 1.f }), 0.f);
			else
				draw->text_clipped(drawlist, var->font.icons[0], logo_min, logo_min + ImVec2(logo, logo), draw->get_clr(clr->accent), "A", NULL, NULL, ImVec2(0.5f, 0.5f));

			draw->text_clipped(drawlist, var->font.inter[0], pos + ImVec2(title_pad + logo + 12.f, 0), pos + ImVec2(size.x, title_h), draw->get_clr(clr->title.label), var->window.name.data(), NULL, NULL, ImVec2(0.f, 0.5f));

			const float cross_w = var->font.icons[1]->CalcTextSizeA(var->font.icons[1]->FontSize, FLT_MAX, -1.f, "B").x;
			const ImRect close_rc(pos + ImVec2(size.x - title_pad - cross_w - 8.f, 16.f), pos + ImVec2(size.x - title_pad + 8.f, title_h - 16.f));
			const bool hovered = IsMouseHoveringRect(close_rc.Min, close_rc.Max, true);

			var->gui.cross = ImLerp(var->gui.cross, hovered ? ImVec4(clr->accent) : ImVec4(clr->title.cross), gui->fixed_speed(8.f));
			draw->text_clipped(drawlist, var->font.icons[1], pos + ImVec2(size.x - title_pad - cross_w, 0), pos + ImVec2(size.x, title_h), draw->get_clr(var->gui.cross), "B", NULL, NULL, ImVec2(0.f, 0.5f));

			if (hovered && IsMouseClicked(ImGuiMouseButton_Left))
				SendMessage(var->winapi.hwnd, WM_CLOSE, 0, 0);
		}

		{
			var->gui.stage_alpha = ImClamp(var->gui.stage_alpha + (gui->fixed_speed(6.f) * (var->gui.current_stage == var->gui.active_stage ? 1.f : -1.f)), 0.f, 1.f);
			var->gui.notify_alpha = ImClamp(var->gui.notify_alpha + (gui->fixed_speed(6.f) * (var->gui.notify_condition ? 1.f : -1.f)), 0.f, 1.f);

			if (var->gui.stage_alpha == 0.f)
			{
				var->gui.active_stage = var->gui.current_stage;
				var->gui.notify_alpha = 0.f;
				var->gui.notify_condition = false;
				var->gui.notify_message.clear();
			}

			gui->push_style_var(ImGuiStyleVar_Alpha, var->gui.stage_alpha);

			const float fw = elements->form.width;
			const float fh = elements->form.field_height;
			const float fg = elements->form.field_gap;

			if (var->gui.active_stage == stage_sign_in || var->gui.active_stage == stage_sign_up)
			{
				const bool registering = var->gui.active_stage == stage_sign_up;
				const float card_w = ImMin(fw, size.x - 40.f);
				const float card_h = registering ? 406.f : 384.f;

				const ImVec2 card_min = pos + ImVec2((size.x - card_w) * 0.5f, ImMax(title_h + (size.y - title_h - card_h) * 0.5f, title_h + 14.f));
				const ImVec2 card_max = card_min + ImVec2(card_w, card_h);

				draw->shadow_rect(drawlist, card_min, card_max, draw->get_clr(clr->panel.shade, 0.55f), 28.f, ImVec2(0, 8), 0, elements->radius);
				gui->panel(card_min, card_max);

				const float inner_x = card_min.x - pos.x + 28.f;
				const float inner_w = card_w - 56.f;

				float y = card_heading(drawlist, pos, card_min, card_w, registering ? var->text.sign_up : var->text.sign_in, registering ? var->text.sign_up_hint : var->text.sign_in_hint);
				const bool enter_pressed = IsKeyPressed(ImGuiKey_Enter, false) || IsKeyPressed(ImGuiKey_KeypadEnter, false);

				if (registering)
				{
					PushID("register");

					gui->set_cursor_pos(ImVec2(inner_x, y));
					gui->text_field("Login", "C", var->gui.sign_up_login, 128, ImVec2(inner_w, fh));

					gui->set_cursor_pos(ImVec2(inner_x, y + fh + fg));
					gui->text_field("Password", "D", var->gui.sign_up_password, 128, ImVec2(inner_w, fh), ImGuiInputTextFlags_Password);

					gui->set_cursor_pos(ImVec2(inner_x, y + (fh + fg) * 2.f));
					gui->text_field("Repeat the password", "D", var->gui.sign_up_repeat_password, 128, ImVec2(inner_w, fh), ImGuiInputTextFlags_Password);

					PopID();

					y += (fh + fg) * 3.f + 2.f;

					gui->set_cursor_pos(ImVec2(inner_x, y));
					if (gui->button(var->text.sign_up, ImVec2(inner_w, elements->library.action_height)) || enter_pressed)
						try_sign_up();

					y += elements->library.action_height + 8.f;

					const char* nmsg = var->gui.notify_message.empty()
						? (var->gui.notify_is_success ? var->text.reg_success.c_str() : var->text.reg_error.c_str())
						: var->gui.notify_message.c_str();

					draw->text_clipped(drawlist, var->font.inter[9], pos + ImVec2(inner_x, y), pos + ImVec2(inner_x + inner_w, y + 18.f),
						draw->get_clr(var->gui.notify_is_success ? clr->notify.success : clr->notify.error, var->gui.notify_alpha),
						nmsg, NULL, NULL, ImVec2(0.5f, 0.5f));

					divider(drawlist, pos + ImVec2(inner_x, y + 34.f), pos + ImVec2(inner_x + inner_w, y + 34.f), "OR");

					if (footer_link(pos, inner_x, inner_x + inner_w, y + 52.f, var->text.have_acc.data(), var->text.sign_in.data()))
					{
						var->gui.notify_condition = false;
						var->gui.current_stage = stage_sign_in;
					}
				}
				else
				{
					gui->set_cursor_pos(ImVec2(inner_x, y));
					gui->text_field("Login", "C", var->gui.sign_in_login, 128, ImVec2(inner_w, fh));

					gui->set_cursor_pos(ImVec2(inner_x, y + fh + fg));
					gui->text_field("Password", "D", var->gui.sign_in_password, 128, ImVec2(inner_w, fh), ImGuiInputTextFlags_Password);

					y += (fh + fg) * 2.f;

					gui->set_cursor_pos(ImVec2(inner_x, y));
					gui->checkbox(var->text.remember, &var->gui.remember_me);

					y += 32.f;

					gui->set_cursor_pos(ImVec2(inner_x, y));
					if (gui->button(var->text.sign_in, ImVec2(inner_w, elements->library.action_height)) || enter_pressed)
						try_sign_in();

					y += elements->library.action_height + 8.f;

					const char* nmsg = var->gui.notify_message.empty() ? var->text.user_dont_found.c_str() : var->gui.notify_message.c_str();
					draw->text_clipped(drawlist, var->font.inter[9], pos + ImVec2(inner_x, y), pos + ImVec2(inner_x + inner_w, y + 18.f),
						draw->get_clr(clr->notify.error, var->gui.notify_alpha), nmsg, NULL, NULL, ImVec2(0.5f, 0.5f));

					divider(drawlist, pos + ImVec2(inner_x, y + 34.f), pos + ImVec2(inner_x + inner_w, y + 34.f), "OR");

					if (footer_link(pos, inner_x, inner_x + inner_w, y + 52.f, var->text.dont_have_acc.data(), var->text.sign_up.data()))
					{
						var->gui.notify_condition = false;
						var->gui.current_stage = stage_sign_up;
					}
				}
			}
			else if (var->gui.active_stage == stage_loading)
			{
				var->gui.loading_timer += gui->fixed_speed(4.f);

				const float cx = size.x * 0.5f;
				const float cy = ImMax((size.y + title_h) * 0.5f, title_h + 90.f);

				gui->set_cursor_pos(ImVec2(cx - 24.f, cy - 60.f));
				gui->loading();

				draw->text_clipped(drawlist, var->font.inter[6], pos + ImVec2(0, cy + 20.f), pos + ImVec2(size.x, cy + 40.f), draw->get_clr(clr->content.text), var->text.checking.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

				if (var->gui.loading_timer >= 4.5f)
				{
					var->gui.loading_timer = 0.f;
					var->gui.current_stage = stage_library;
				}
			}
			else if (var->gui.active_stage == stage_library)
			{
				const int index = ImClamp(var->gui.selected_product, 0, k_product_count - 1);

				const float pad = elements->pad;
				const float top = title_h + pad;
				const float bottom = size.y - pad;

				const float list_w = ImClamp(size.x * elements->library.list_ratio, elements->library.list_min_width, elements->library.list_max_width);

				const ImVec2 list_min = pos + ImVec2(pad, top);
				const ImVec2 list_max = pos + ImVec2(pad + list_w, bottom);
				const ImVec2 detail_min = pos + ImVec2(pad + list_w + pad, top);
				const ImVec2 detail_max = pos + ImVec2(size.x - pad, bottom);

				gui->panel(list_min, list_max);
				gui->panel(detail_min, detail_max);

				// Left: section header, the rows, the account block at the foot.
				{
					char count[8]{};
					snprintf(count, sizeof(count), "%d", k_product_count);

					draw->text_clipped(drawlist, var->font.inter[8], list_min + ImVec2(16, 14), list_min + ImVec2(list_w - 16.f, 32.f), draw->get_clr(clr->content.description), var->text.library.data(), NULL, NULL, ImVec2(0.f, 0.5f));
					draw->text_clipped(drawlist, var->font.inter[8], list_min + ImVec2(16, 14), list_min + ImVec2(list_w - 16.f, 32.f), draw->get_clr(clr->content.dim), count, NULL, NULL, ImVec2(1.f, 0.5f));
					draw->rect_filled(drawlist, list_min + ImVec2(12, 42), ImVec2(list_max.x - 12.f, list_min.y + 43.f), draw->get_clr(clr->content.line));

					const float row_h = elements->library.row_height;
					const float row_gap = elements->library.row_gap;
					const float rows_y = list_min.y - pos.y + 54.f;

					for (int i = 0; i < k_product_count; i++)
					{
						gui->set_cursor_pos(ImVec2(list_min.x - pos.x + 10.f, rows_y + i * (row_h + row_gap)));
						gui->product_row(var->text.products[i], var->text.product_subtitle[i], var->text.product_online[i], i, &var->gui.selected_product, ImVec2(list_w - 20.f, row_h));
					}

					const float account_h = elements->library.account_height;
					const float account_y = list_max.y - account_h;

					draw->rect_filled(drawlist, ImVec2(list_min.x + 12.f, account_y), ImVec2(list_max.x - 12.f, account_y + 1.f), draw->get_clr(clr->content.line));

					draw->text_clipped(drawlist, var->font.inter[6], ImVec2(list_min.x + 16.f, account_y + 14.f), ImVec2(list_max.x - 70.f, account_y + 30.f), draw->get_clr(clr->content.text), var->gui.user.data(), NULL, NULL, ImVec2(0.f, 0.5f));

					const float out_w = var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, var->text.sign_out.data()).x;

					if (link(ImVec2(list_max.x - pos.x - 14.f - out_w, account_y - pos.y + 20.f), var->font.inter[9], clr->content.description, var->text.sign_out.data()))
					{
						session::clear();

						var->gui.sign_in_password[0] = '\0';
						var->gui.remember_me = false;
						var->gui.current_stage = stage_sign_in;
					}
				}

				// Right: hero, the three stat tiles, live telemetry strip, the action row.
				{
					const float inner_x = detail_min.x + 16.f;
					const float inner_w = (detail_max.x - detail_min.x) - 32.f;
					const float action_h = elements->library.action_height;
					const float tile_h = elements->library.tile_height;
					const float telem_h = 26.f;
					const int tile_cols = inner_w >= 340.f ? 3 : 1;
					const int tile_rows = 3 / tile_cols;
					const float tiles_h = tile_rows * tile_h + (tile_rows - 1) * 10.f;

					const float reserved = tiles_h + telem_h + action_h + 16.f * 4.f + 10.f;
					const float hero_h = ImMax((detail_max.y - detail_min.y) - reserved, elements->library.hero_min);

					const ImVec2 hero_min(inner_x, detail_min.y + 16.f);
					const ImVec2 hero_max(inner_x + inner_w, hero_min.y + hero_h);

					gui->hero(drawlist, hero_min, hero_max, var->gui.product_banner_texture[index], var->text.products[index], var->text.product_subtitle[index]);

					const float tiles_y = hero_max.y + 16.f;
					const float tile_w = tile_cols == 3 ? (inner_w - 20.f) / 3.f : inner_w;

					std::string live_status = var->text.product_online[index] ? var->text.status_safe : var->text.status_down;
					if (index == 0)
					{
						if (snap.menu_running)
							live_status = "Injected";
						else if (snap.driver_loaded)
							live_status = "Driver Active";
					}

					const std::string_view labels[3] = { var->text.status_label, var->text.update_label, var->text.expiry_label };
					const std::string_view values[3] =
					{
						live_status,
						var->text.product_update[index],
						var->text.product_expiry[index]
					};

					for (int i = 0; i < 3; i++)
					{
						const float tx = tile_cols == 3 ? inner_x + i * (tile_w + 10.f) : inner_x;
						const float ty = tile_cols == 3 ? tiles_y : tiles_y + i * (tile_h + 10.f);

						const ImColor col = i == 0
							? (var->text.product_online[index] ? clr->notify.success : clr->notify.error)
							: clr->content.text;

						gui->stat_tile(drawlist, ImVec2(tx, ty), ImVec2(tx + tile_w, ty + tile_h), i, labels[i], values[i], col);
					}

					// Live telemetry + auto-close toggle strip
					const float telem_y = tiles_y + tiles_h + 12.f;
					{
						char telem_buf[160];
						if (index == 0)
						{
							snprintf(telem_buf, sizeof(telem_buf), "Driver: %s   |   ROB RUN: %s",
								snap.driver_loaded ? "Active" : "Not Loaded",
								snap.game_pid ? "Running" : "Waiting");
						}
						else
						{
							snprintf(telem_buf, sizeof(telem_buf), "ROB RUN: %s   |   Usermode + Trace Clean",
								snap.game_pid ? "Running (will close)" : "Closed");
						}

						const ImVec2 dot_pos(inner_x + 5.f, telem_y + telem_h * 0.5f);
						const bool green_dot = (index == 0) ? (snap.driver_loaded || snap.game_pid != 0) : true;
						draw->circle_filled(drawlist, dot_pos, 3.5f, draw->get_clr(green_dot ? clr->notify.success : clr->content.dim), 10);

						draw->text_clipped(drawlist, var->font.inter[9],
							ImVec2(inner_x + 16.f, telem_y),
							ImVec2(inner_x + inner_w - 170.f, telem_y + telem_h),
							draw->get_clr(clr->content.description), telem_buf, NULL, NULL, ImVec2(0.f, 0.5f));

						if (index == 0)
						{
							const float ac_w = 14.f + 9.f + var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, var->text.auto_close.c_str()).x;
							gui->set_cursor_pos(ImVec2(inner_x + inner_w - ac_w - pos.x, telem_y - pos.y + 4.f));
							gui->checkbox(var->text.auto_close, &var->gui.auto_close);
						}
					}

					// Action row: key field + launch button.
					const float launch_w = ImMin(170.f, inner_w * 0.45f);
					const float action_y = detail_max.y - 16.f - action_h;
					const float field_w = ImMax(inner_w - launch_w - 16.f, 120.f);

					gui->set_cursor_pos(ImVec2(inner_x - pos.x, action_y - pos.y));
					gui->text_field(var->text.license, "D", var->gui.license_key, 128, ImVec2(field_w, action_h));

					gui->set_cursor_pos(ImVec2(inner_x + inner_w - launch_w - pos.x, action_y - pos.y));
					if (gui->outline_button(var->text.launch, ImVec2(launch_w, action_h)))
					{
						if (var->gui.license_key[0])
							session::save_license(var->gui.license_key);

						const backend::job_kind kind = (index == 0)
							? backend::job_kind::external_load
							: backend::job_kind::full_spoof;
						if (backend::start_job(kind, (index == 0) && var->gui.auto_close))
							var->gui.current_stage = stage_working;
					}
				}
			}
			else if (var->gui.active_stage == stage_working)
			{
				const float card_w = ImMin(660.f, size.x - 60.f);
				const float card_h = ImMin(420.f, size.y - title_h - 48.f);
				const ImVec2 card_min = pos + ImVec2((size.x - card_w) * 0.5f, title_h + (size.y - title_h - card_h) * 0.5f);
				const ImVec2 card_max = card_min + ImVec2(card_w, card_h);

				draw->shadow_rect(drawlist, card_min, card_max, draw->get_clr(clr->panel.shade, 0.55f), 28.f, ImVec2(0, 8), 0, elements->radius);
				gui->panel(card_min, card_max);

				const float cx = card_min.x + card_w * 0.5f;
				gui->set_cursor_pos(ImVec2(cx - pos.x - 24.f, card_min.y - pos.y + 34.f));
				gui->loading();

				const int idx = ImClamp(var->gui.selected_product, 0, k_product_count - 1);
				const char* head = snap.headline.empty() ? var->text.products[idx].c_str() : snap.headline.c_str();
				draw->text_clipped(drawlist, var->font.inter[6],
					ImVec2(card_min.x + 24.f, card_min.y + 84.f),
					ImVec2(card_max.x - 24.f, card_min.y + 106.f),
					draw->get_clr(clr->content.text), head, NULL, NULL, ImVec2(0.5f, 0.5f));

				gui->progress(drawlist,
					ImVec2(card_min.x + 28.f, card_min.y + 118.f),
					ImVec2(card_max.x - 28.f, card_min.y + 124.f),
					snap.progress);

				draw_log_lines(drawlist,
					ImVec2(card_min.x + 24.f, card_min.y + 142.f),
					ImVec2(card_max.x - 24.f, card_max.y - 24.f),
					snap.logs);

				if (snap.finished)
				{
					var->gui.injecting_timer = 0.f;
					var->gui.current_stage = snap.succeeded ? stage_launched : stage_error;
				}
			}
			else if (var->gui.active_stage == stage_launched)
			{
				var->gui.injecting_timer += gui->fixed_speed(4.f);

				const int idx = ImClamp(var->gui.selected_product, 0, k_product_count - 1);
				const float cx = size.x * 0.5f;
				const float cy = ImMax((size.y + title_h) * 0.5f, title_h + 90.f);

				draw->circle_filled(drawlist, pos + ImVec2(cx, cy - 46.f), 30.f, draw->get_clr(clr->notify.success, 0.12f), 32);
				draw->circle(drawlist, pos + ImVec2(cx, cy - 46.f), 30.f, draw->get_clr(clr->notify.success, 0.45f), 32, 1.f);

				const ImVec2 center = pos + ImVec2(cx, cy - 46.f);

				draw->line(drawlist, center + ImVec2(-11, 1), center + ImVec2(-3, 9), draw->get_clr(clr->notify.success), 2.2f);
				draw->line(drawlist, center + ImVec2(-3, 9), center + ImVec2(12, -8), draw->get_clr(clr->notify.success), 2.2f);

				const char* ok_msg = (idx == 1) ? var->text.spoofed.c_str() : var->text.injecting.c_str();
				draw->text_clipped(drawlist, var->font.inter[6], pos + ImVec2(0, cy + 4.f), pos + ImVec2(size.x, cy + 22.f), draw->get_clr(clr->content.text), ok_msg, NULL, NULL, ImVec2(0.5f, 0.5f));
				draw->text_clipped(drawlist, var->font.inter[9], pos + ImVec2(0, cy + 26.f), pos + ImVec2(size.x, cy + 44.f), draw->get_clr(clr->content.dim), var->text.products[idx].data(), NULL, NULL, ImVec2(0.5f, 0.5f));

				gui->set_cursor_pos(ImVec2(cx - 90.f, cy + 62.f));
				if (gui->outline_button(var->text.back, ImVec2(180.f, 38.f)) || var->gui.injecting_timer >= 18.f)
				{
					var->gui.injecting_timer = 0.f;
					backend::reset_finished_state();
					var->gui.current_stage = stage_library;
				}
			}
			else if (var->gui.active_stage == stage_error)
			{
				const float card_w = ImMin(660.f, size.x - 60.f);
				const float card_h = ImMin(420.f, size.y - title_h - 48.f);
				const ImVec2 card_min = pos + ImVec2((size.x - card_w) * 0.5f, title_h + (size.y - title_h - card_h) * 0.5f);
				const ImVec2 card_max = card_min + ImVec2(card_w, card_h);

				draw->shadow_rect(drawlist, card_min, card_max, draw->get_clr(clr->panel.shade, 0.55f), 28.f, ImVec2(0, 8), 0, elements->radius);
				gui->panel(card_min, card_max);

				const ImVec2 center(card_min.x + card_w * 0.5f, card_min.y + 46.f);
				draw->circle_filled(drawlist, center, 22.f, draw->get_clr(clr->notify.error, 0.12f), 28);
				draw->circle(drawlist, center, 22.f, draw->get_clr(clr->notify.error, 0.45f), 28, 1.f);
				draw->line(drawlist, center + ImVec2(-7, -7), center + ImVec2(7, 7), draw->get_clr(clr->notify.error), 2.0f);
				draw->line(drawlist, center + ImVec2(7, -7), center + ImVec2(-7, 7), draw->get_clr(clr->notify.error), 2.0f);

				const char* title = snap.needs_reboot ? "Restart Required" : "Launch Failed";
				draw->text_clipped(drawlist, var->font.inter[7],
					ImVec2(card_min.x + 24.f, card_min.y + 78.f),
					ImVec2(card_max.x - 24.f, card_min.y + 102.f),
					draw->get_clr(clr->content.text), title, NULL, NULL, ImVec2(0.5f, 0.5f));

				const char* err_line = snap.error_text.empty() ? "An error occurred." : snap.error_text.c_str();
				draw->text_clipped(drawlist, var->font.inter[9],
					ImVec2(card_min.x + 24.f, card_min.y + 104.f),
					ImVec2(card_max.x - 24.f, card_min.y + 124.f),
					draw->get_clr(clr->notify.error), err_line, NULL, NULL, ImVec2(0.5f, 0.5f));

				draw_log_lines(drawlist,
					ImVec2(card_min.x + 24.f, card_min.y + 136.f),
					ImVec2(card_max.x - 24.f, card_max.y - 74.f),
					snap.logs);

				const float btn_w = 190.f;
				gui->set_cursor_pos(ImVec2((card_min.x - pos.x) + (card_w - btn_w) * 0.5f, (card_max.y - pos.y) - 56.f));
				if (gui->outline_button(var->text.back, ImVec2(btn_w, 38.f)))
				{
					backend::reset_finished_state();
					var->gui.current_stage = stage_library;
				}
			}

			gui->pop_style_var();

			if (var->gui.active_stage == stage_sign_in || var->gui.active_stage == stage_sign_up || var->gui.active_stage == stage_loading)
			{
				const char* address = "discord.gg/supplymarket";
				const float text_w = var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, address).x;
				const float start = size.x * 0.5f - (20.f + 8.f + text_w) * 0.5f;
				const float foot_y = size.y - 40.f;

				bool open_link = false;

				gui->set_cursor_pos(ImVec2(start, foot_y));
				open_link |= gui->social_button("F");

				open_link |= link(ImVec2(start + 28.f, foot_y + 2.f), var->font.inter[9], clr->content.description, address);

				if (open_link)
					ShellExecuteW(nullptr, L"open", L"https://discord.gg/supplymarket", nullptr, nullptr, SW_SHOWNORMAL);
			}
		}

		gui->move_window(var->winapi.hwnd, var->winapi.rc);
	}
	gui->end();
}
