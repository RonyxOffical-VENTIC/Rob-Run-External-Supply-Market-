#ifndef ICOMOON_ICONS_H
#define ICOMOON_ICONS_H

#define ICON_IMAGE_30 "\uea26"
#define ICON_PLAY_FILL_2 "\uea25"
#define ICON_GROUP "\uea23"
#define ICON_FRAME_54 "\uea20"
#define ICON_CHECKS_LINE "\uea21"
#define ICON_RIGHT_LINE_1 "\uea22"
#define ICON_UP_SMALL_FILL "\uea1e"
#define ICON_DOWN_SMALL_FILL "\uea1f"
#define ICON_ALERT_TRIANGLE "\ue903"
#define ICON_ALIGN_BOTTOM "\ue906"
#define ICON_ALIGN_CENTER "\ue908"
#define ICON_ANDROID "\ue90c"
#define ICON_APP "\ue910"
#define ICON_APP_DOTS "\ue914"
#define ICON_APPLE "\ue918"
#define ICON_APPROVED "\ue91a"
#define ICON_APPSTORE "\ue91c"
#define ICON_AWARD "\ue920"
#define ICON_BABY_CARRIAGE "\ue922"
#define ICON_BANK "\ue924"
#define ICON_BATTERY "\ue927"
#define ICON_BELL "\ue92a"
#define ICON_BELL_BADGE "\ue92c"
#define ICON_BOOK "\ue92f"
#define ICON_BOOK_2 "\ue931"
#define ICON_BOOK_3 "\ue933"
#define ICON_BOOKMARK "\ue936"
#define ICON_BOX "\ue939"
#define ICON_BOX_2 "\ue93c"
#define ICON_BREAD "\ue93f"
#define ICON_BRIDGE "\ue943"
#define ICON_BRIEFCASE "\ue946"
#define ICON_BRUSH "\ue949"
#define ICON_BRUSH_2 "\ue94b"
#define ICON_BUG "\ue94d"
#define ICON_BUILDING "\ue94f"
#define ICON_BUS "\ue953"
#define ICON_CAKE "\ue957"
#define ICON_CALENDAR "\ue95c"
#define ICON_CAMERA "\ue95e"
#define ICON_CAMERA_SQUARE "\ue960"
#define ICON_CAMPGROUND "\ue963"
#define ICON_CANDLE "\ue965"
#define ICON_CAR "\ue967"
#define ICON_CERTIFICATE "\ue96b"
#define ICON_CHART_PIE "\ue96f"
#define ICON_CHECK_CIRCLE "\ue971"
#define ICON_CHIP "\ue973"
#define ICON_CLAPPERBOARD "\ue975"
#define ICON_CLIPBOARD "\ue97a"
#define ICON_CLOCK "\ue97e"
#define ICON_CLOUD_LIGHTNING "\ue982"
#define ICON_CLOUD_SNOW "\ue984"
#define ICON_COIN_STACK "\ue989"
#define ICON_COMPASS "\ue98c"
#define ICON_COMPUTER_CAMERA "\ue98e"
#define ICON_COMPUTER_CAMERA_OFF "\ue991"
#define ICON_CONFETTI "\ue995"
#define ICON_CREDIT_CARD "\ue998"
#define ICON_CURRENCY_EURO "\ue99b"
#define ICON_DASHBOARD "\ue99d"
#define ICON_DISCOUNT "\ue9a1"
#define ICON_DISK "\ue9a5"
#define ICON_FILE "\ue9a8"
#define ICON_FIRE "\ue9ab"
#define ICON_FOLDER_OPEN "\ue9ad"
#define ICON_FOLDER_UPLOAD "\ue9af"
#define ICON_G_TRANSLATE "\ue9b1"
#define ICON_ID_CARD "\ue9b6"
#define ICON_INFO "\ue9bb"
#define ICON_LAMP "\ue9be"
#define ICON_LAMP_2 "\ue9c1"
#define ICON_LOCATION "\ue9c6"
#define ICON_MARKER "\ue9cc"
#define ICON_MENU "\ue9ce"
#define ICON_MESSAGE "\ue9d2"
#define ICON_MESSAGE_2 "\ue9d5"
#define ICON_MESSAGE_3 "\ue9d8"
#define ICON_MOON_2 "\ue9da"
#define ICON_MOON_STARS "\ue9dc"
#define ICON_PALETTE "\ue9df"
#define ICON_ROCKET "\ue9e3"
#define ICON_SETTINGS "\ue9e6"
#define ICON_SHOPPING_BAG "\ue9e8"
#define ICON_SLIDESHOW "\ue9ec"
#define ICON_SMARTPHONE "\ue9f0"
#define ICON_SMARTPHONE_VIBRATION "\ue9f2"
#define ICON_SMARTWATCH "\ue9f6"
#define ICON_SUN "\ue9f9"
#define ICON_TARGET "\uea02"
#define ICON_TOGGLE "\uea04"
#define ICON_TRANSLATION "\uea06"
#define ICON_UPLOAD_FILE "\uea0c"
#define ICON_USER "\uea0f"
#define ICON_USER_CARD "\uea11"
#define ICON_WORLD "\uea14"
#define ICON_ADD_CIRCLE "\uea17"
#define ICON_AIRPLAY "\uea19"
#define ICON_ALERT_OCTAGON "\uea1b"
#define ICON_AI_FILL "\ue900"
#define ICON_SPARKLES_2_FILL "\ue901"
#define ICON_SPARKLES_FILL "\ue902"
#define ICON_FULLSCREEN_LINE "\ue9c7"
#define ICON_FULLSCREEN_EXIT_LINE "\ue9c8"
#define ICON_LEFT_LINE "\ue9c9"

#include <unordered_map>
#include <vector>
#include <cstdint>

static std::unordered_map<uint32_t, std::vector<uint32_t>> g_icon_colors {
	{0xEA26, {ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.0F, 0.0F, 0.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.557F, 0.055F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.067F, 0.988F, 0.992F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.424F, 1.0F, 0.063F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.416F, 0.051F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.537F, 1.0F, 0.09F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.09F, 0.886F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.051F, 0.49F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.682F, 0.063F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.067F, 0.682F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.059F, 0.247F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.063F, 0.867F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.067F, 0.553F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.31F, 0.067F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.059F, 0.78F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.067F, 0.675F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.067F, 0.416F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.149F, 0.035F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.914F, 0.071F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.686F, 0.067F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.38F, 0.075F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.553F, 0.055F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.247F, 0.078F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.741F, 1.0F, 0.059F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.933F, 1.0F, 0.082F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.439F, 0.086F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.808F, 0.067F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.247F, 1.0F, 0.063F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.067F, 1.0F, 0.306F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.078F, 1.0F, 0.749F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.329F, 1.0F, 0.094F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.059F, 1.0F, 0.216F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.075F, 1.0F, 0.518F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.078F, 1.0F, 0.11F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.62F, 0.2F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.475F, 0.149F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.118F, 1.0F, 0.886F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.157F, 0.937F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.467F, 1.0F, 0.169F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.349F, 0.204F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.129F, 0.153F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.522F, 1.0F, 0.208F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.145F, 0.537F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.137F, 0.353F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.188F, 0.4F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.808F, 0.106F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.725F, 0.208F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.192F, 0.937F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.929F, 0.122F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.216F, 0.678F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.133F, 0.824F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.161F, 0.267F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.157F, 0.651F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.22F, 0.494F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.165F, 0.439F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.196F, 0.122F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.141F, 0.337F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.098F, 0.224F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.996F, 0.988F, 0.184F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.886F, 0.231F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.718F, 0.176F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.561F, 0.176F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.271F, 0.216F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.388F, 0.227F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.769F, 1.0F, 0.165F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.443F, 0.251F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.796F, 0.196F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.302F, 1.0F, 0.212F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.145F, 1.0F, 0.114F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.161F, 1.0F, 0.263F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.192F, 1.0F, 0.671F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.235F, 1.0F, 0.796F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.561F, 0.31F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.263F, 1.0F, 0.941F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.224F, 0.894F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.384F, 1.0F, 0.31F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.314F, 0.263F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.6F, 1.0F, 0.278F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.686F, 1.0F, 0.243F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.227F, 0.741F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.247F, 0.537F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.302F, 0.275F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.306F, 0.424F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.886F, 0.224F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.239F, 0.839F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.992F, 0.322F, 0.992F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.945F, 0.255F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.322F, 0.671F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.298F, 0.627F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.322F, 0.392F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.373F, 0.49F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.243F, 0.271F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.953F, 1.0F, 0.322F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.839F, 1.0F, 0.227F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.867F, 0.329F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.718F, 0.31F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.408F, 0.384F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.518F, 0.384F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.29F, 1.0F, 0.384F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.212F, 1.0F, 0.404F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.318F, 1.0F, 0.565F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.259F, 1.0F, 0.537F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.682F, 0.412F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.784F, 0.427F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.51F, 0.443F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.388F, 1.0F, 0.953F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.325F, 0.988F, 0.996F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.396F, 0.89F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.4F, 1.0F, 0.376F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.557F, 1.0F, 0.404F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.718F, 1.0F, 0.384F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.824F, 1.0F, 0.361F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.388F, 0.761F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.361F, 0.553F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.859F, 0.404F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.384F, 0.835F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.992F, 0.455F, 0.992F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.941F, 0.408F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.471F, 0.71F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.451F, 0.631F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.439F, 0.459F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.945F, 1.0F, 0.416F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.765F, 0.427F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.627F, 0.459F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.588F, 0.31F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.475F, 0.49F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.408F, 1.0F, 0.498F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.576F, 0.514F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.722F, 0.525F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.847F, 0.576F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.451F, 1.0F, 0.957F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.922F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.561F, 1.0F, 0.482F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.722F, 1.0F, 0.486F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.867F, 1.0F, 0.494F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.494F, 0.612F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.914F, 0.545F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.486F, 0.902F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.596F, 0.953F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.58F, 0.847F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.596F, 0.725F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.6F, 0.639F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.965F, 0.561F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.792F, 0.561F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.714F, 0.608F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.596F, 0.576F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.478F, 1.0F, 0.655F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.537F, 1.0F, 0.612F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.506F, 1.0F, 0.812F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.702F, 0.627F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.906F, 0.671F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.773F, 0.714F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.561F, 1.0F, 0.91F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.631F, 0.992F, 0.988F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.553F, 0.78F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.573F, 0.91F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.592F, 1.0F, 0.569F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.867F, 1.0F, 0.557F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.702F, 1.0F, 0.573F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.992F, 0.725F, 0.992F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.659F, 0.749F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.659F, 0.804F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.894F, 1.0F, 0.671F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.914F, 0.678F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.843F, 0.698F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.788F, 0.745F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.584F, 1.0F, 0.745F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.667F, 1.0F, 0.839F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.831F, 0.796F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.737F, 1.0F, 0.882F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.722F, 0.984F, 0.992F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.698F, 0.902F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.69F, 1.0F, 0.698F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.812F, 1.0F, 0.694F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.784F, 0.929F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.867F, 1.0F, 0.816F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.949F, 0.82F, 1.F}), ImGui::ColorConvertFloat4ToU32({1.0F, 0.875F, 0.843F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.886F, 0.898F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.933F, 0.851F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.765F, 0.933F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.851F, 0.992F, 0.988F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.8F, 1.0F, 0.812F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.882F, 1.0F, 0.918F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.996F, 0.878F, 0.984F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.988F, 0.996F, 0.933F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.996F, 0.976F, 0.882F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.945F, 0.957F, 1.0F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.992F, 0.988F, 0.984F, 1.F})}}, 
	{0xEA25, {ImGui::ColorConvertFloat4ToU32({1.0F, 1.0F, 1.0F, 1.F})}}, 
	{0xEA23, {ImGui::ColorConvertFloat4ToU32({1.0F, 1.0F, 1.0F, 0.5F}), ImGui::ColorConvertFloat4ToU32({1.0F, 1.0F, 1.0F, 1.F})}}, 
	{0xEA20, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA21, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA22, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA1E, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA1F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE903, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE906, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE908, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE90C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE910, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE914, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE918, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE91A, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE91C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE920, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE922, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE924, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE927, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE92A, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE92C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE92F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE931, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE933, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE936, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE939, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE93C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE93F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE943, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE946, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE949, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE94B, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE94D, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE94F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE953, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE957, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE95C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE95E, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE960, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE963, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE965, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE967, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE96B, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE96F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE971, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE973, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE975, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE97A, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE97E, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE982, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE984, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE989, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE98C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE98E, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE991, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE995, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE998, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE99B, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE99D, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9A1, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9A5, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9A8, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9AB, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9AD, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9AF, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9B1, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9B6, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9BB, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9BE, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9C1, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9C6, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9CC, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9CE, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9D2, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9D5, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9D8, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9DA, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9DC, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9DF, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9E3, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9E6, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9E8, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9EC, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9F0, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9F2, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9F6, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xE9F9, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA02, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA04, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xEA06, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA0C, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA0F, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xEA11, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA14, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA17, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xEA19, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F})}}, 
	{0xEA1B, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 0.3F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F}), ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE900, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE901, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE902, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9C7, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9C8, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}, 
	{0xE9C9, {ImGui::ColorConvertFloat4ToU32({0.502F, 0.498F, 0.761F, 1.F})}}
};
#endif // ICOMOON_ICONS_H
