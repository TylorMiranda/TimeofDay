#include "Menu.h"

#include "Core/Clock.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <numbers>

// Drawn with the game's own menu system, so its text uses whatever font the installed UI mods supply.
// The game's Sleep/Wait menu stays open underneath, hidden, and does the actual waiting or sleeping.
namespace TOD::Menu
{
	namespace
	{
		using namespace TOD::Core;

		constexpr auto kName = "TimeOfDayMenu"sv;
		constexpr auto kShell = "timeofday"sv;
		constexpr auto kSettingsPath = "Data/SKSE/Plugins/TimeOfDay.json";
		constexpr double kHeight = 900;
		constexpr double kWidth = 1560;
		constexpr double kPi = std::numbers::pi;

		constexpr std::uint32_t kText = 0xEAE2D0;
		constexpr std::uint32_t kDim = 0x8E918C;
		constexpr std::uint32_t kAccent = 0xE0B65A;
		constexpr std::uint32_t kPanel = 0x0E1014;
		constexpr std::uint32_t kBox = 0x1B1F26;

		bool twelveHour = true;
		bool handingOver = false;  // our menu is closing because the game's menu is now waiting

		void LoadSettings()
		{
			try {
				std::ifstream file{ kSettingsPath };
				if (file) {
					const auto json = nlohmann::json::parse(file);
					twelveHour = json.value("twelveHour", true);
				}
			} catch (const std::exception& e) {
				REX::WARN("{} could not be read: {}", kSettingsPath, e.what());
			}
		}

		void SaveSettings()
		{
			try {
				std::ofstream file{ kSettingsPath };
				file << nlohmann::json{ { "twelveHour", twelveHour } }.dump(1);
			} catch (const std::exception& e) {
				REX::WARN("{} could not be written: {}", kSettingsPath, e.what());
			}
		}

		struct Picture
		{
			double width;
			double height;
		};

		[[nodiscard]] std::optional<Picture> FindArt(const std::string& a_name)
		{
			RE::BSResourceNiBinaryStream stream{ "Interface/TimeOfDay/art/" + a_name + ".dds" };
			std::array<std::uint32_t, 5> header{};
			if (!stream.good() || !stream.read(header.data(), sizeof(header)) || header[0] != 0x20534444 || header[3] == 0 || header[4] == 0)
				return std::nullopt;
			return Picture{ static_cast<double>(header[4]), static_cast<double>(header[3]) };
		}

		RE::SleepWaitMenu* GameMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			return ui ? ui->GetMenu<RE::SleepWaitMenu>(RE::SleepWaitMenu::MENU_NAME).get() : nullptr;
		}

		void ShowGameMenu(bool a_visible)
		{
			if (auto* menu = GameMenu(); menu && menu->uiMovie)
				menu->uiMovie->SetVisible(a_visible);
		}

		/** @brief Calls one of the game menu's own button handlers, as its buttons would. */
		bool CallGameMenu(const char* a_method, std::optional<double> a_hours)
		{
			auto* menu = GameMenu();
			if (!menu || !menu->fxDelegate || !menu->uiMovie) {
				REX::ERROR("The game's Sleep/Wait menu is not open, so {} could not be passed on", a_method);
				return false;
			}
			RE::GFxValue arg{ a_hours.value_or(0.0) };
			menu->fxDelegate->Callback(menu->uiMovie.get(), a_method, a_hours ? std::addressof(arg) : nullptr, a_hours ? 1 : 0);
			return true;
		}

		[[nodiscard]] Moment Now()
		{
			Moment now;
			if (const auto* calendar = RE::Calendar::GetSingleton()) {
				now.year = static_cast<int>(calendar->GetYear());
				now.month = std::clamp(static_cast<int>(calendar->GetMonth()), 0, 11);
				now.day = std::clamp(static_cast<int>(calendar->GetDay()), 1, 31);
				now.minute = std::clamp(static_cast<int>(calendar->GetHour() * 60.0F), 0, kMinutesPerDay - 1);
				now.weekday = static_cast<int>(calendar->GetDayOfWeek() % 7);
			}
			return now;
		}

		// A movie clip with the drawing calls the menu needs (same helper as Blood, Birth, & Banner).
		class Clip
		{
		public:
			Clip() = default;
			explicit Clip(RE::GFxValue a_value) :
				_clip(std::move(a_value)) {}

			[[nodiscard]] bool          Valid() const { return _clip.IsDisplayObject(); }
			[[nodiscard]] RE::GFxValue& Value() { return _clip; }

			void Set(const char* a_name, double a_value) { _clip.SetMember(a_name, RE::GFxValue{ a_value }); }
			void Set(const char* a_name, bool a_value) { _clip.SetMember(a_name, RE::GFxValue{ a_value }); }

			[[nodiscard]] double Get(const char* a_name) const
			{
				RE::GFxValue value;
				return _clip.GetMember(a_name, std::addressof(value)) && value.IsNumber() ? value.GetNumber() : 0;
			}

			[[nodiscard]] Clip Child(const char* a_name) const
			{
				RE::GFxValue value;
				_clip.GetMember(a_name, std::addressof(value));
				return Clip{ std::move(value) };
			}

			Clip Empty()
			{
				RE::GFxValue child;
				const auto   name = "c" + std::to_string(_next);
				_clip.CreateEmptyMovieClip(std::addressof(child), name.c_str(), _next++);
				return Clip{ std::move(child) };
			}

			Clip Attach(const char* a_symbol)
			{
				RE::GFxValue child;
				const auto   name = "c" + std::to_string(_next);
				_clip.AttachMovie(std::addressof(child), a_symbol, name.c_str(), _next++);
				return Clip{ std::move(child) };
			}

			template <class... Args>
			void Call(const char* a_name, Args... a_args)
			{
				if constexpr (sizeof...(Args) == 0) {
					_clip.Invoke(a_name);
				} else {
					const std::array<RE::GFxValue, sizeof...(Args)> args{ RE::GFxValue{ a_args }... };
					_clip.Invoke(a_name, nullptr, args.data(), args.size());
				}
			}

			void Rect(double a_x, double a_y, double a_w, double a_h, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("beginFill", static_cast<double>(a_colour), a_alpha);
				Path({ a_x, a_y, a_x + a_w, a_y, a_x + a_w, a_y + a_h, a_x, a_y + a_h, a_x, a_y });
				Call("endFill");
			}

			void Fill(const std::vector<std::vector<double>>& a_paths, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("beginFill", static_cast<double>(a_colour), a_alpha);
				for (const auto& path : a_paths) {
					Path(path);
				}
				Call("endFill");
			}

			void Line(const std::vector<std::vector<double>>& a_paths, double a_width, std::uint32_t a_colour, double a_alpha = 100)
			{
				Call("lineStyle", a_width, static_cast<double>(a_colour), a_alpha);
				for (const auto& path : a_paths) {
					Path(path);
				}
				_clip.Invoke("lineStyle");  // no arguments turns the line off
			}

		private:
			void Path(const std::vector<double>& a_points)
			{
				for (std::size_t i = 0; i + 1 < a_points.size(); i += 2) {
					Call(i == 0 ? "moveTo" : "lineTo", a_points[i], a_points[i + 1]);
				}
			}

			RE::GFxValue _clip;
			std::int32_t _next{ 1 };
		};

		enum class Hit
		{
			kDial,
			kModeTime,
			kModeDate,
			kTyped,
			kAm,
			kPm,
			kTwelve,
			kTwentyFour,
			kWait,
			kSleep,
			kCancel
		};

		struct Area
		{
			double x, y, w, h;
			Hit what;
		};

		enum class Mode
		{
			kTime,
			kDate
		};

		enum class Source
		{
			kDial,
			kTyped
		};

		class View :
			public RE::IMenu,
			public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			View()
			{
				using Flag = RE::UI_MENU_FLAGS;
				menuFlags.set(Flag::kPausesGame, Flag::kUsesCursor, Flag::kUsesMenuContext, Flag::kModal, Flag::kUpdateUsesCursor);
				inputContext = Context::kMenuMode;
				depthPriority = RE::UI_DEPTH_PRIORITY::kPauseMenu;

				auto* loader = RE::BSScaleformManager::GetSingleton();
				if (!loader->LoadMovieEx(this, kShell, RE::GFxMovieView::ScaleModeType::kNoScale, 0.0F, [](RE::GFxMovieDef*) {}) || !uiMovie) {
					REX::ERROR("The menu's base file did not load");
					return;
				}
				uiMovie->SetViewScaleMode(RE::GFxMovieView::ScaleModeType::kNoScale);
				RE::GFxValue root;
				uiMovie->GetVariable(std::addressof(root), "_root");
				_root = Clip{ std::move(root) };

				if (auto* menu = GameMenu())
					_canSleep = menu->GetRuntimeData().isSleeping;
				_now = Now();
				_dialMinute = (_now.minute / kDialStepMinutes * kDialStepMinutes + 60) % kMinutesPerDay;
				_haveDay = FindArt("day").has_value();
				_haveNight = FindArt("night").has_value();
				_haveMasser = FindArt("masser").has_value();
				_haveSecunda = FindArt("secunda").has_value();
				if (auto* input = RE::BSInputDeviceManager::GetSingleton())
					input->AddEventSink(this);
				Layout();
				_dirty = true;
			}

			~View() override
			{
				if (auto* input = RE::BSInputDeviceManager::GetSingleton())
					input->RemoveEventSink(this);
			}

			static RE::IMenu* Create() { return new View(); }

			void AdvanceMovie(float a_interval, std::uint32_t a_time) override
			{
				if (!uiMovie || !_root.Valid() || !GameMenu()) {
					Close();
					return;
				}
				if (_dragging)
					Drag();
				if (_dirty) {
					_dirty = false;
					Draw();
				}
				RE::IMenu::AdvanceMovie(a_interval, a_time);
			}

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				for (auto* event = a_events ? *a_events : nullptr; event && !_closing; event = event->next) {
					if (const auto* button = event->AsButtonEvent())
						Press(*button);
				}
				return RE::BSEventNotifyControl::kContinue;
			}

		private:
			// Input

			void Press(const RE::ButtonEvent& a_button)
			{
				const auto id = a_button.GetIDCode();
				const auto device = a_button.GetDevice();
				if (device == RE::INPUT_DEVICE::kMouse) {
					if (id == 0 && a_button.IsDown())
						Click();
					else if (id == 0 && a_button.IsUp())
						_dragging = false;
					else if ((id == 8 || id == 9) && a_button.IsDown())
						Step(id == 8 ? 1 : -1);
					return;
				}
				if (!a_button.IsDown())
					return;
				if (device == RE::INPUT_DEVICE::kGamepad) {
					switch (id) {
					case 0x0004:
					case 0x0100:
						Step(-1);
						break;
					case 0x0008:
					case 0x0200:
						Step(1);
						break;
					case 0x1000:
						Confirm(_canSleep);
						break;
					case 0x2000:
						Cancel();
						break;
					case 0x8000:
						SetMode(_mode == Mode::kTime ? Mode::kDate : Mode::kTime);
						break;
					default:
						break;
					}
					return;
				}
				if (device != RE::INPUT_DEVICE::kKeyboard)
					return;
				static constexpr std::array<std::pair<std::uint32_t, char>, 20> digits{ {
					{ 2, '1' }, { 3, '2' }, { 4, '3' }, { 5, '4' }, { 6, '5' }, { 7, '6' }, { 8, '7' }, { 9, '8' }, { 10, '9' }, { 11, '0' },
					{ 79, '1' }, { 80, '2' }, { 81, '3' }, { 75, '4' }, { 76, '5' }, { 77, '6' }, { 71, '7' }, { 72, '8' }, { 73, '9' }, { 82, '0' },
				} };
				for (const auto& [code, digit] : digits) {
					if (code == id) {
						Type(digit);
						return;
					}
				}
				switch (id) {
				case 14:  // Backspace
					if (!_typed.empty()) {
						_typed.pop_back();
						_source = _typed.empty() ? Source::kDial : Source::kTyped;
						Changed();
					}
					break;
				case 30:  // A
					SetPm(false);
					break;
				case 25:  // P
					SetPm(true);
					break;
				case 203:
					Step(-1);
					break;
				case 205:
					Step(1);
					break;
				case 15:  // Tab
					SetMode(_mode == Mode::kTime ? Mode::kDate : Mode::kTime);
					break;
				case 28:
				case 156:
					Confirm(_canSleep);
					break;
				case 1:  // Esc
					Cancel();
					break;
				default:
					break;
				}
			}

			[[nodiscard]] std::optional<std::pair<double, double>> Mouse() const
			{
				RE::GFxValue x;
				RE::GFxValue y;
				uiMovie->GetVariable(std::addressof(x), "_root._xmouse");
				uiMovie->GetVariable(std::addressof(y), "_root._ymouse");
				if (!x.IsNumber() || !y.IsNumber())
					return std::nullopt;
				return std::pair{ (x.GetNumber() - _x) / _scale, (y.GetNumber() - _y) / _scale };
			}

			void Click()
			{
				const auto mouse = Mouse();
				if (!mouse)
					return;
				const auto [px, py] = *mouse;
				for (const auto& a : _areas) {
					if (px < a.x || py < a.y || px >= a.x + a.w || py >= a.y + a.h)
						continue;
					switch (a.what) {
					case Hit::kDial:
						_dragging = true;
						Drag();
						break;
					case Hit::kModeTime:
						SetMode(Mode::kTime);
						break;
					case Hit::kModeDate:
						SetMode(Mode::kDate);
						break;
					case Hit::kTyped:
						_source = _typed.empty() ? _source : Source::kTyped;
						Changed();
						break;
					case Hit::kAm:
						SetPm(false);
						break;
					case Hit::kPm:
						SetPm(true);
						break;
					case Hit::kTwelve:
					case Hit::kTwentyFour:
						twelveHour = a.what == Hit::kTwelve;
						_typed.clear();
						_source = Source::kDial;
						SaveSettings();
						Changed();
						break;
					case Hit::kWait:
						Confirm(false);
						break;
					case Hit::kSleep:
						Confirm(true);
						break;
					case Hit::kCancel:
						Cancel();
						break;
					}
					return;
				}
			}

			void Drag()
			{
				const auto mouse = Mouse();
				if (!mouse)
					return;
				const double dx = mouse->first - kDialX;
				const double dy = mouse->second - kDialY;
				if (dx * dx + dy * dy < 1)
					return;
				const double turns = std::atan2(dx, -dy) / (2 * kPi);
				if (_mode == Mode::kTime) {
					const int minute = DialToMinute(turns);
					if (minute != _dialMinute || _source != Source::kDial) {
						_dialMinute = minute;
						_source = Source::kDial;
						_typed.clear();
						Changed();
					}
				} else if (const int days = DialToDays(turns); days != _days) {
					_days = days;
					Changed();
				}
			}

			void Step(int a_direction)
			{
				if (_mode == Mode::kTime) {
					_dialMinute = ((_source == Source::kTyped ? TypedMinute().value_or(_dialMinute) : _dialMinute) + a_direction * kDialStepMinutes + kMinutesPerDay) % kMinutesPerDay;
					_source = Source::kDial;
					_typed.clear();
				} else {
					_days = std::clamp(_days + a_direction, 1, kMaxDays);
				}
				Changed();
			}

			void Type(char a_digit)
			{
				if (_mode == Mode::kDate)
					SetMode(Mode::kTime);
				if (_typed.size() >= 4)
					_typed.clear();
				_typed.push_back(a_digit);
				_source = Source::kTyped;
				Changed();
			}

			void SetPm(bool a_pm)
			{
				if (!twelveHour)
					return;
				_pm = a_pm;
				if (_typed.empty()) {
					const int hour = _dialMinute / 60 % 12 + (a_pm ? 12 : 0);
					_dialMinute = hour * 60 + _dialMinute % 60;
				}
				Changed();
			}

			void SetMode(Mode a_mode)
			{
				if (_mode != a_mode) {
					_mode = a_mode;
					Changed();
				}
			}

			void Changed()
			{
				RE::PlaySound("UIMenuFocus");
				_dirty = true;
			}

			[[nodiscard]] std::optional<int> TypedMinute() const
			{
				const int minute = ParseTyped(_typed, twelveHour, _pm);
				return minute < 0 ? std::nullopt : std::optional{ minute };
			}

			/** @brief Minutes to pass, or nothing while the typed time is incomplete. */
			[[nodiscard]] std::optional<int> Minutes() const
			{
				if (_mode == Mode::kDate)
					return _days * kMinutesPerDay;
				if (_source == Source::kTyped) {
					const auto typed = TypedMinute();
					return typed ? std::optional{ MinutesUntil(_now.minute, *typed) } : std::nullopt;
				}
				return MinutesUntil(_now.minute, _dialMinute);
			}

			void Confirm(bool a_sleep)
			{
				if (a_sleep && !_canSleep)
					return;
				const auto minutes = Minutes();
				if (!minutes)
					return;
				const double hours = *minutes / 60.0;
				REX::INFO("{} for {:.2f} hours", a_sleep ? "Sleeping" : "Waiting", hours);
				RE::PlaySound("UIMenuOK");
				handingOver = true;
				ShowGameMenu(true);
				if (!CallGameMenu("OK", hours))
					handingOver = false;
				Close();
			}

			void Cancel()
			{
				RE::PlaySound("UIMenuCancel");
				Close();
			}

			void Close()
			{
				if (!_closing) {
					_closing = true;
					RE::UIMessageQueue::GetSingleton()->AddMessage(kName, RE::UI_MESSAGE_TYPE::kHide, nullptr);
				}
			}

			// Layout and drawing

			static constexpr double kDialX = 450;
			static constexpr double kDialY = 450;
			static constexpr double kRing = 410;
			static constexpr double kDisc = 370;
			static constexpr double kSide = 930;

			void Layout()
			{
				const auto rect = uiMovie->GetVisibleFrameRect();
				const double sw = rect.right - rect.left;
				const double sh = rect.bottom - rect.top;
				_scale = (std::min)(sw * 0.94 / kWidth, sh * 0.94 / kHeight);
				_x = rect.left + (sw - kWidth * _scale) / 2;
				_y = rect.top + (sh - kHeight * _scale) / 2;
				_screen = { rect.left, rect.top, sw, sh };
			}

			void Draw()
			{
				if (_content.Valid())
					_content.Call("removeMovieClip");
				_areas.clear();
				_content = _root.Empty();
				_content.Rect(_screen[0], _screen[1], _screen[2], _screen[3], 0x000000, 55);
				auto view = _content.Empty();
				view.Set("_x", _x);
				view.Set("_y", _y);
				view.Set("_xscale", _scale * 100);
				view.Set("_yscale", _scale * 100);
				view.Rect(0, 0, kWidth, kHeight, kPanel, 92);
				view.Line({ { 0, 0, kWidth, 0, kWidth, kHeight, 0, kHeight, 0, 0 } }, 2, kAccent, 60);

				const auto minutes = Minutes();
				const int target = minutes ? (_now.minute + *minutes) % kMinutesPerDay : (_source == Source::kTyped ? _now.minute : _dialMinute);
				DrawDial(view, target);
				DrawSide(view, minutes, target);
			}

			static std::vector<double> Circle(double a_x, double a_y, double a_r, int a_points = 72)
			{
				std::vector<double> path;
				for (int i = 0; i <= a_points; ++i) {
					const double a = 2 * kPi * i / a_points;
					path.push_back(a_x + a_r * std::cos(a));
					path.push_back(a_y + a_r * std::sin(a));
				}
				return path;
			}

			void Art(Clip& a_on, const char* a_name, double a_x, double a_y, double a_w, double a_h, double a_alpha)
			{
				const auto art = FindArt(a_name);
				if (!art)
					return;
				auto frame = a_on.Empty();
				frame.Empty().Call("loadMovie", (std::string("TimeOfDay/art/") + a_name + ".dds").c_str());
				frame.Set("_x", a_x);
				frame.Set("_y", a_y);
				frame.Set("_xscale", a_w / art->width * 100);
				frame.Set("_yscale", a_h / art->height * 100);
				frame.Set("_alpha", a_alpha);
			}

			void Body(Clip& a_on, double a_arc, double a_radius, double a_size, std::uint32_t a_colour, const char* a_art, bool a_haveArt, double a_glow)
			{
				if (a_arc < 0)
					return;
				const double angle = kPi * (1 - a_arc);
				const double x = kDialX + a_radius * std::cos(angle);
				const double y = kDialY - a_radius * std::sin(angle);
				if (a_glow > 0)
					a_on.Fill({ Circle(x, y, a_size * 2.2) }, a_colour, a_glow);
				if (a_haveArt)
					Art(a_on, a_art, x - a_size, y - a_size, a_size * 2, a_size * 2, 100);
				else
					a_on.Fill({ Circle(x, y, a_size) }, a_colour);
			}

			void DrawDial(Clip& a_view, int a_target)
			{
				const auto sky = SkyAt(a_target);
				auto disc = a_view.Empty();

				// Sky from its top colour down to the horizon colour, in bands.
				constexpr int bands = 36;
				for (int i = 0; i < bands; ++i) {
					const double y0 = kDialY - kDisc + i * kDisc / bands;
					disc.Rect(kDialX - kDisc, y0, kDisc * 2, kDisc / bands + 1, Mix(sky.top, sky.horizon, static_cast<double>(i) / (bands - 1)));
				}
				if (sky.night > 0.05) {
					std::uint32_t seed = 0x9E3779B9;
					for (int i = 0; i < 140; ++i) {
						seed = seed * 1664525 + 1013904223;
						const double sx = kDialX - kDisc + (seed >> 8) % static_cast<std::uint32_t>(kDisc * 2);
						seed = seed * 1664525 + 1013904223;
						const double sy = kDialY - kDisc + (seed >> 8) % static_cast<std::uint32_t>(kDisc);
						const double size = 1.2 + (seed >> 28) * 0.15;
						disc.Rect(sx, sy, size, size, 0xFFFFFF, sky.night * (55 + (seed >> 24) % 45));
					}
				}
				Body(disc, SunArc(a_target), kDisc * 0.78, 26, 0xFFE7A3, "sun", false, 22);
				Body(disc, MoonArc(a_target, 0.0), kDisc * 0.78, 30, 0xD9A08A, "masser", _haveMasser, 0);
				Body(disc, MoonArc(a_target, 1.5), kDisc * 0.70, 15, 0xD5DAE6, "secunda", _haveSecunda, 0);

				// The valley: the artwork for day and night, cross-faded and tinted by the sky; else a plain foreground.
				if (_haveDay || _haveNight) {
					if (_haveDay)
						Art(disc, "day", kDialX - kDisc, kDialY - kDisc, kDisc * 2, kDisc * 2, (1 - sky.night) * 100);
					if (_haveNight)
						Art(disc, "night", kDialX - kDisc, kDialY - kDisc, kDisc * 2, kDisc * 2, (_haveDay ? sky.night : 1) * 100);
					disc.Rect(kDialX - kDisc, kDialY - kDisc, kDisc * 2, kDisc * 2, sky.horizon, 12);
				} else {
					const auto ground = Mix(0x2C3B2A, 0x06090B, sky.night);
					disc.Fill({ { kDialX - kDisc, kDialY + 10, kDialX - kDisc * 0.55, kDialY - 40, kDialX - kDisc * 0.2, kDialY + 5, kDialX + kDisc * 0.15, kDialY - 60,
								  kDialX + kDisc * 0.6, kDialY - 15, kDialX + kDisc, kDialY + 20, kDialX + kDisc, kDialY + kDisc, kDialX - kDisc, kDialY + kDisc,
								  kDialX - kDisc, kDialY + 10 } },
						ground);
					disc.Line({ { kDialX - kDisc, kDialY, kDialX + kDisc, kDialY } }, 1.5, Mix(sky.horizon, 0x000000, 0.3), 60);
				}

				auto mask = a_view.Empty();
				mask.Fill({ Circle(kDialX, kDialY, kDisc, 120) }, 0);
				const RE::GFxValue maskValue = mask.Value();
				disc.Value().Invoke("setMask", nullptr, std::addressof(maskValue), 1);

				// The ring: one turn is a day in Time mode, 24 days in Date mode.
				auto ring = a_view.Empty();
				ring.Line({ Circle(kDialX, kDialY, kRing, 120) }, 30, kBox, 100);
				ring.Line({ Circle(kDialX, kDialY, kDisc, 120) }, 3, kAccent, 70);
				for (int i = 0; i < 24; ++i) {
					const double a = 2 * kPi * i / 24;
					const bool major = i % 6 == 0;
					const double inner = kRing - (major ? 14 : 8);
					ring.Line({ { kDialX + inner * std::sin(a), kDialY - inner * std::cos(a), kDialX + (kRing + (major ? 14 : 8)) * std::sin(a), kDialY - (kRing + (major ? 14 : 8)) * std::cos(a) } },
						major ? 3 : 1.5, kDim, 90);
					if (major) {
						const std::string label = _mode == Mode::kDate ? (i == 0 ? "24 days" : std::to_string(i) + " days") : FormatTime(i * 60, twelveHour);
						Text(ring, label, kDialX + (kRing + 46) * std::sin(a), kDialY - (kRing + 46) * std::cos(a) - 14, 20, kDim, 0, 0.5);
					}
				}
				const bool dialActive = _mode == Mode::kDate || _source == Source::kDial;
				const double turns = _mode == Mode::kDate ? static_cast<double>(_days % kMaxDays) / kMaxDays : static_cast<double>(_dialMinute) / kMinutesPerDay;
				const double knobX = kDialX + kRing * std::sin(2 * kPi * turns);
				const double knobY = kDialY - kRing * std::cos(2 * kPi * turns);
				ring.Fill({ Circle(knobX, knobY, 24) }, dialActive ? kAccent : kDim, dialActive ? 100 : 45);
				ring.Line({ Circle(knobX, knobY, 24) }, 2, 0x000000, 60);
				_areas.push_back({ kDialX - kRing - 40, kDialY - kRing - 40, (kRing + 40) * 2, (kRing + 40) * 2, Hit::kDial });
			}

			void Button(Clip& a_on, double a_x, double a_y, double a_w, double a_h, std::string_view a_label, bool a_selected, bool a_enabled, Hit a_hit, double a_size = 26)
			{
				a_on.Rect(a_x, a_y, a_w, a_h, a_selected ? kAccent : kBox, a_enabled ? 100 : 40);
				a_on.Line({ { a_x, a_y, a_x + a_w, a_y, a_x + a_w, a_y + a_h, a_x, a_y + a_h, a_x, a_y } }, 1.5, kAccent, a_enabled ? 70 : 25);
				Text(a_on, a_label, a_x + a_w / 2, a_y + (a_h - a_size * 1.25) / 2, a_size, a_selected ? 0x15110A : (a_enabled ? kText : kDim), a_w - 16, 0.5);
				if (a_enabled)
					_areas.push_back({ a_x, a_y, a_w, a_h, a_hit });
			}

			void DrawSide(Clip& a_view, std::optional<int> a_minutes, int a_target)
			{
				auto side = a_view.Empty();
				const double x = kSide;
				const double w = kWidth - kSide - 50;
				Text(side, "Time of Day", x, 40, 46, kText);
				Text(side, "Now: " + FormatDate(_now) + ", " + FormatTime(_now.minute, twelveHour), x, 108, 22, kDim, w);

				Button(side, x, 160, 150, 52, "Time", _mode == Mode::kTime, true, Hit::kModeTime);
				Button(side, x + 160, 160, 150, 52, "Date", _mode == Mode::kDate, true, Hit::kModeDate);

				// The typed time. It greys out while the dial is in charge, and the dial's knob greys out while it is.
				const bool typedActive = _mode == Mode::kTime && _source == Source::kTyped;
				Text(side, _mode == Mode::kDate ? "Days ahead" : "Wait until", x, 238, 22, kDim);
				side.Rect(x, 270, 300, 96, kBox, typedActive ? 100 : 45);
				side.Line({ { x, 270, x + 300, 270, x + 300, 366, x, 366, x, 270 } }, 2, typedActive ? kAccent : kDim, typedActive ? 90 : 40);
				std::string shown;
				if (_mode == Mode::kDate) {
					shown = std::to_string(_days) + (_days == 1 ? " day" : " days");
				} else if (typedActive) {
					shown = _typed;
					if (shown.size() > 2)
						shown.insert(shown.size() - 2, ":");
					shown += '_';
				} else {
					shown = FormatTime(_dialMinute, false);
					if (twelveHour) {
						shown = FormatTime(_dialMinute, true);
						shown = shown.substr(0, shown.find(' '));
					}
				}
				Text(side, shown, x + 150, 284, 56, typedActive || _mode == Mode::kDate ? kText : kDim, 280, 0.5);
				_areas.push_back({ x, 270, 300, 96, Hit::kTyped });
				if (twelveHour && _mode == Mode::kTime) {
					const bool pm = typedActive ? _pm : _dialMinute >= 12 * 60;
					Button(side, x + 316, 270, 90, 44, "AM", !pm, true, Hit::kAm, 22);
					Button(side, x + 316, 322, 90, 44, "PM", pm, true, Hit::kPm, 22);
				}
				Button(side, x, 386, 150, 44, "12 hour", twelveHour, true, Hit::kTwelve, 20);
				Button(side, x + 160, 386, 150, 44, "24 hour", !twelveHour, true, Hit::kTwentyFour, 20);

				if (a_minutes) {
					const auto then = Advance(_now, *a_minutes);
					Text(side, FormatTime(a_target, twelveHour), x, 470, 64, kAccent, w);
					Text(side, FormatDate(then), x, 552, 26, kText, w);
					const int days = *a_minutes / kMinutesPerDay;
					const int hours = *a_minutes % kMinutesPerDay / 60;
					const int mins = *a_minutes % 60;
					std::string passes = "Passes ";
					if (days)
						passes += std::to_string(days) + (days == 1 ? " day " : " days ");
					if (hours)
						passes += std::to_string(hours) + (hours == 1 ? " hour " : " hours ");
					if (mins || (!days && !hours))
						passes += std::to_string(mins) + " minutes";
					Text(side, passes, x, 600, 22, kDim, w);
				} else {
					Text(side, twelveHour ? "Type a time like 630, then A or P" : "Type a time like 1830", x, 490, 24, kDim, w);
				}

				const bool ready = a_minutes.has_value();
				Button(side, x, 780, 170, 70, "Wait", false, ready, Hit::kWait, 30);
				Button(side, x + 185, 780, 170, 70, "Sleep", false, ready && _canSleep, Hit::kSleep, 30);
				Button(side, x + 370, 780, 170, 70, "Cancel", false, true, Hit::kCancel, 30);
				if (!_canSleep)
					Text(side, "Sleep needs a bed, tent or bedroll", x, 740, 19, kDim, w);
			}

			double Text(Clip& a_on, std::string_view a_text, double a_x, double a_y, double a_size, std::uint32_t a_colour, double a_max = 0, double a_align = 0)
			{
				auto line = a_on.Attach("TODLine");
				auto field = line.Child("t");
				if (!field.Valid())
					return 0;
				auto scale = a_size / 20;
				field.Set("_width", 1600.0);
				field.Value().SetText(std::string(a_text).c_str());
				field.Set("textColor", static_cast<double>(a_colour));
				const auto natural = field.Get("textWidth") + 4;
				if (a_max > 0 && natural * scale > a_max)
					scale = a_max / natural;
				line.Set("_xscale", scale * 100);
				line.Set("_yscale", scale * 100);
				line.Set("_x", a_x - natural * scale * a_align);
				line.Set("_y", a_y);
				return natural * scale;
			}

			Clip _root;
			Clip _content;
			std::vector<Area> _areas;
			std::array<double, 4> _screen{};
			double _x{ 0 };
			double _y{ 0 };
			double _scale{ 1 };

			Moment _now;
			Mode _mode{ Mode::kTime };
			Source _source{ Source::kDial };
			int _dialMinute{ 0 };
			int _days{ 1 };
			std::string _typed;
			bool _pm{ false };
			bool _canSleep{ false };
			bool _haveDay{ false };
			bool _haveNight{ false };
			bool _haveMasser{ false };
			bool _haveSecunda{ false };
			bool _dragging{ false };
			bool _dirty{ false };
			bool _closing{ false };
		};

		/** @brief Puts the dial over the game's Sleep/Wait menu when it opens, and hands back when ours closes. */
		class Watcher : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			static Watcher* GetSingleton()
			{
				static Watcher singleton;
				return std::addressof(singleton);
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (!a_event)
					return RE::BSEventNotifyControl::kContinue;
				if (a_event->menuName == RE::SleepWaitMenu::MENU_NAME) {
					if (a_event->opening) {
						handingOver = false;
						SKSE::GetTaskInterface()->AddUITask([] {
							ShowGameMenu(false);
							RE::UIMessageQueue::GetSingleton()->AddMessage(kName, RE::UI_MESSAGE_TYPE::kShow, nullptr);
						});
					} else {
						handingOver = false;
						RE::UIMessageQueue::GetSingleton()->AddMessage(kName, RE::UI_MESSAGE_TYPE::kHide, nullptr);
					}
				} else if (a_event->menuName == kName && !a_event->opening && !handingOver) {
					// Closed without choosing: close the game's menu too, the way its own Cancel does.
					SKSE::GetTaskInterface()->AddUITask([] {
						if (GameMenu() && !CallGameMenu("Cancel", std::nullopt))
							RE::UIMessageQueue::GetSingleton()->AddMessage(RE::SleepWaitMenu::MENU_NAME, RE::UI_MESSAGE_TYPE::kHide, nullptr);
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Register()
	{
		auto* ui = RE::UI::GetSingleton();
		if (!ui)
			return;
		LoadSettings();
		ui->Register(kName, View::Create);
		ui->AddEventSink<RE::MenuOpenCloseEvent>(Watcher::GetSingleton());
		REX::INFO("Time of Day is ready; art found: day {}, night {}", FindArt("day").has_value(), FindArt("night").has_value());
	}
}
