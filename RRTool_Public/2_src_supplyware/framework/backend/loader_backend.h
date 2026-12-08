#pragma once
#include <windows.h>
#include <string>
#include <vector>

namespace backend
{
	enum class job_kind : int
	{
		none = 0,
		external_load,
		external_menu_only,
		driver_map_only,
		full_spoof
	};

	enum class log_level : int
	{
		info = 0,
		ok,
		err,
		warn
	};

	struct log_entry
	{
		std::string tag;
		std::string text;
		log_level level{ log_level::info };
	};

	struct status_snapshot
	{
		bool driver_loaded{ false };
		unsigned long game_pid{ 0 };
		bool menu_running{ false };
		bool busy{ false };
		bool finished{ false };
		bool succeeded{ false };
		bool needs_reboot{ false };
		job_kind active_job{ job_kind::none };
		float progress{ 0.f };
		std::string headline;
		std::string error_text;
		std::vector<log_entry> logs;
	};

	void init(HWND hwnd);
	void shutdown();
	void set_username(const std::string& user);
	void refresh_telemetry();
	bool start_job(job_kind kind, bool auto_close);
	void reset_finished_state();
	status_snapshot snapshot();
}
