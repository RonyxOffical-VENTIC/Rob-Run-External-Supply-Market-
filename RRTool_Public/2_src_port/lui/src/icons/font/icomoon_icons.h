#ifndef ICOMOON_ICONS_H
#define ICOMOON_ICONS_H

#define ICON_ICONS8_CURSOR_1 "\ue903"
#define ICON_GEN015 "\ue900"
#define ICON_AIR_CONDITION_FILL "\ue902"
#define ICON_IRON "\uefd1"
#define ICON_COAL "\uefd9"
#define ICON_DIAMOND "\uefe1"
#define ICON_GOLD "\uefe9"
#define ICON_MESSAGE_2 "\ueeb8"
#define ICON_MESSAGE_3 "\ueebb"
#define ICON_MOON_2 "\ueebd"
#define ICON_MOON_STARS "\ueebf"
#define ICON_PALETTE "\ueec2"
#define ICON_ROCKET "\ueec6"
#define ICON_SETTINGS "\ueec9"
#define ICON_SHOPPING_BAG "\ueecb"
#define ICON_SLIDESHOW "\ueecf"
#define ICON_SMARTPHONE "\ueed3"
#define ICON_SMARTPHONE_VIBRATION "\ueed5"
#define ICON_SMARTWATCH "\ueed9"
#define ICON_SUN "\ueedc"
#define ICON_TARGET "\ueee5"
#define ICON_TOGGLE "\ueee7"
#define ICON_TRANSLATION "\ueee9"
#define ICON_UPLOAD_FILE "\ueeef"
#define ICON_USER "\ueef2"
#define ICON_USER_CARD "\ueef4"
#define ICON_WORLD "\ueef7"
#define ICON_ADD_CIRCLE "\ueefa"
#define ICON_AIRPLAY "\ueefc"
#define ICON_ALERT_OCTAGON "\ueefe"
#define ICON_ALERT_TRIANGLE "\uef01"
#define ICON_ALIGN_BOTTOM "\uef04"
#define ICON_ALIGN_CENTER "\uef06"
#define ICON_ANDROID "\uef0a"
#define ICON_APP "\uef0e"
#define ICON_APP_DOTS "\uef12"
#define ICON_APPLE "\uef16"
#define ICON_APPROVED "\uef18"
#define ICON_APPSTORE "\uef1a"
#define ICON_AWARD "\uef1e"
#define ICON_BABY_CARRIAGE "\uef20"
#define ICON_BANK "\uef22"
#define ICON_BATTERY "\uef25"
#define ICON_BELL "\uef28"
#define ICON_BELL_BADGE "\uef2a"
#define ICON_BOOK "\uef2d"
#define ICON_BOOK_2 "\uef2f"
#define ICON_BOOK_3 "\uef31"
#define ICON_BOOKMARK "\uef34"
#define ICON_BOX "\uef37"
#define ICON_BOX_2 "\uef3a"
#define ICON_BREAD "\uef3d"
#define ICON_BRIDGE "\uef41"
#define ICON_BRIEFCASE "\uef44"
#define ICON_BRUSH "\uef47"
#define ICON_BRUSH_2 "\uef49"
#define ICON_BUG "\uef4b"
#define ICON_BUILDING "\uef4d"
#define ICON_BUS "\uef51"
#define ICON_CAKE "\uef55"
#define ICON_CALENDAR "\uef5a"
#define ICON_CAMERA "\uef5c"
#define ICON_CAMERA_SQUARE "\uef5e"
#define ICON_CAMPGROUND "\uef61"
#define ICON_CANDLE "\uef63"
#define ICON_CAR "\uef65"
#define ICON_CERTIFICATE "\uef69"
#define ICON_CHART_PIE "\uef6d"
#define ICON_CHECK_CIRCLE "\uef6f"
#define ICON_CHIP "\uef71"
#define ICON_CLAPPERBOARD "\uef73"
#define ICON_CLIPBOARD "\uef78"
#define ICON_CLOCK "\uef7c"
#define ICON_CLOUD_LIGHTNING "\uef80"
#define ICON_CLOUD_SNOW "\uef82"
#define ICON_COIN_STACK "\uef87"
#define ICON_COMPASS "\uef8a"
#define ICON_COMPUTER_CAMERA "\uef8c"
#define ICON_COMPUTER_CAMERA_OFF "\uef8f"
#define ICON_CONFETTI "\uef93"
#define ICON_CREDIT_CARD "\uef96"
#define ICON_CURRENCY_EURO "\uef99"
#define ICON_DASHBOARD "\uef9b"
#define ICON_DISCOUNT "\uef9f"
#define ICON_DISK "\uefa3"
#define ICON_FILE "\uefa6"
#define ICON_FIRE "\uefa9"
#define ICON_FOLDER_OPEN "\uefab"
#define ICON_FOLDER_UPLOAD "\uefad"
#define ICON_G_TRANSLATE "\uefaf"
#define ICON_ID_CARD "\uefb4"
#define ICON_INFO "\uefb9"
#define ICON_LAMP "\uefbc"
#define ICON_LAMP_2 "\uefbf"
#define ICON_LOCATION "\uefc4"
#define ICON_MARKER "\uefc7"
#define ICON_MENU "\uefc9"
#define ICON_MESSAGE "\uefcd"

#include <unordered_map>
#include <vector>
#include <cstdint>

static std::unordered_map<uint32_t, std::vector<uint32_t>> g_icon_colors {
	{0xE903, {ImGui::ColorConvertFloat4ToU32({1.0F, 1.0F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F})}}, 
	{0xE900, {ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F})}}, 
	{0xE902, {ImGui::ColorConvertFloat4ToU32({0.035F, 0.141F, 0.294F, 1.F})}}, 
	{0xEFD1, {ImGui::ColorConvertFloat4ToU32({0.349F, 0.365F, 0.365F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.424F, 0.439F, 0.439F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.584F, 0.627F, 0.635F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.404F, 0.416F, 0.416F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.4F, 0.412F, 0.416F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.655F, 0.698F, 0.706F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.463F, 0.486F, 0.49F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.463F, 0.486F, 0.49F, 1.F})}}, 
	{0xEFD9, {ImGui::ColorConvertFloat4ToU32({0.086F, 0.09F, 0.075F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.145F, 0.145F, 0.141F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.204F, 0.204F, 0.192F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.102F, 0.102F, 0.098F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.137F, 0.141F, 0.133F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.18F, 0.188F, 0.18F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.125F, 0.125F, 0.122F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.125F, 0.125F, 0.122F, 1.F})}}, 
	{0xEFE1, {ImGui::ColorConvertFloat4ToU32({0.51F, 0.784F, 0.863F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.706F, 0.902F, 0.941F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.851F, 1.0F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.627F, 0.863F, 0.902F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.627F, 0.863F, 0.902F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.922F, 1.0F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.706F, 0.902F, 0.941F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.706F, 0.902F, 0.941F, 1.F})}}, 
	{0xEFE9, {ImGui::ColorConvertFloat4ToU32({0.792F, 0.518F, 0.082F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.863F, 0.588F, 0.153F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.902F, 0.537F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.91F, 0.733F, 0.38F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.945F, 0.69F, 0.282F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.91F, 0.584F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.871F, 0.773F, 0.408F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.871F, 0.773F, 0.408F, 1.F})}}, 
	{0xEEB8, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEBB, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEBD, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEBF, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEC2, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEC6, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEC9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEECB, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEECF, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEED3, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEED5, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEED9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEDC, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEE5, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEE7, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEE9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEEF, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEF2, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEF4, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEF7, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEFA, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEEFC, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEEFE, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF01, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF04, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF06, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF0A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF0E, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF12, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF16, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF18, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF1A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF1E, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF20, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF22, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF25, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF28, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF2A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF2D, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF2F, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF31, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF34, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF37, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF3A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF3D, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF41, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF44, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF47, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF49, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF4B, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF4D, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF51, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF55, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF5A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF5C, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF5E, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF61, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF63, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF65, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF69, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF6D, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF6F, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF71, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF73, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF78, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF7C, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF80, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF82, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF87, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF8A, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF8C, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF8F, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF93, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF96, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF99, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEF9B, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEF9F, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFA3, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFA6, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFA9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEFAB, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFAD, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFAF, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFB4, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFB9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFBC, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEFBF, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFC4, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEFC7, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}, 
	{0xEFC9, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F})}}, 
	{0xEFCD, {ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.224F, 0.973F, 1.F})}}
};
#endif // ICOMOON_ICONS_H
