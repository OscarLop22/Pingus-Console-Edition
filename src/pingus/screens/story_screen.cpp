// Pingus - A free Lemmings clone
// Copyright (C) 2002 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "pingus/screens/story_screen.hpp"

#include <algorithm>

#include <strut/utf8.hpp>

#include "engine/display/display.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/gui/surface_button.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/sound/sound.hpp"
#include "pingus/fonts.hpp"
#include "pingus/gettext.h"
#include "pingus/globals.hpp"
#include "pingus/screens/credits.hpp"
#include "pingus/screens/split_screen.hpp"

#ifdef __3DS__
#  include "n3ds/n3ds.hpp"
#endif
#include "util/pathname.hpp"

namespace pingus {

class StoryScreenComponent : public pingus::gui::Component
{
private:
  Sprite background;
  Sprite blackboard;

  std::string display_text;
  float time_passed;

  bool page_displayed_completly;

  pingus::worldmap::WorldmapStory* story;
  std::vector<pingus::worldmap::StoryPage> pages;
  Sprite page_surface;
  pingus::worldmap::StoryPage  current_page;
  bool m_credits;
  /** 3DS: title and picture on the top screen, the text on the bottom
      (touch) screen, the area below the screen. */
  bool m_split;

public:
  StoryScreenComponent (pingus::worldmap::WorldmapStory *arg_pages, bool credits);
  ~StoryScreenComponent() override {}

  void draw (DrawingContext& gc) override;
  void update(float delta) override;

  void skip_story();
  /** starts to display the next text page */
  void next_text();
  pingus::worldmap::WorldmapStory* get_story() const { return story; }

private:
  StoryScreenComponent(StoryScreenComponent const&);
  StoryScreenComponent & operator=(StoryScreenComponent const&);
};

class StoryScreenContinueButton : public pingus::gui::SurfaceButton
{
private:
  StoryScreenComponent* story_comp;
public:
  /** 3DS: drawn at 2x, on the touch screen it then has the size it has on
      a PC screen. */
  bool m_big;
  static constexpr int kBigScale = 2;

  StoryScreenContinueButton(StoryScreenComponent* arg_story_comp, int x, int y)
    : pingus::gui::SurfaceButton(x, y,
                         "core/misc/next",
                         "core/misc/next",
                         "core/misc/next_hover"),
      story_comp(arg_story_comp),
      m_big(false)
  {
#ifdef __3DS__
    m_big = n3ds::split_screen_available();
#endif
  }

  void draw(DrawingContext& gc) override
  {
    if (!m_big)
    {
      SurfaceButton::draw(gc);
      return;
    }
    Sprite const& sprite = mouse_over ? button_mouse_over_surface : button_surface;
    int const w = sprite.get_width();
    int const h = sprite.get_height();
    gc.draw_region(sprite, Rect(0, 0, w, h),
                   Rect(x_pos, y_pos, x_pos + w * kBigScale, y_pos + h * kBigScale));
  }

  bool is_at(int x, int y) override
  {
    if (!m_big)
      return SurfaceButton::is_at(x, y);
    return x > x_pos && x < x_pos + button_surface.get_width() * kBigScale &&
           y > y_pos && y < y_pos + button_surface.get_height() * kBigScale;
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    pingus::sound::PingusSound::play_sound ("tick");
  }

  void on_click() override
  {
    story_comp->next_text();
  }

private:
  StoryScreenContinueButton(StoryScreenContinueButton const&);
  StoryScreenContinueButton & operator=(StoryScreenContinueButton const&);
};

class StoryScreenSkipButton : public pingus::gui::SurfaceButton
{
private:
  StoryScreenComponent* story_comp;

public:
  StoryScreenSkipButton(StoryScreenComponent* arg_story_comp, int x, int y)
    : pingus::gui::SurfaceButton(x, y, "", "", ""), // FIXME: Little fugly way to do a text button
      story_comp(arg_story_comp)
  {
  }

  void draw (DrawingContext& gc) override
  {
    gc.print_right(pingus::fonts::chalk_small, Vector2i(x_pos, y_pos), _("skip"));
  }

  bool is_at(int x, int y) override
  {
    return
      x > x_pos - static_cast<int>(pingus::fonts::chalk_small.get_width(_("skip"))) &&
      x < x_pos &&
      y > y_pos &&
      y < y_pos + pingus::fonts::chalk_small.get_height();
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    pingus::sound::PingusSound::play_sound ("tick");
  }

  void on_click() override
  {
    story_comp->skip_story();
  }

private:
  StoryScreenSkipButton(StoryScreenSkipButton const&);
  StoryScreenSkipButton & operator=(StoryScreenSkipButton const&);
};

StoryScreen::StoryScreen(prio::ReaderMapping const& reader, bool credits) :
  story(new pingus::worldmap::WorldmapStory(reader)),
  story_comp(),
  continue_button(nullptr),
  skip_button(nullptr),
  m_credits(credits)
{
  story_comp = gui_manager->create<StoryScreenComponent>(story.get(), m_credits);
  continue_button = gui_manager->create<StoryScreenContinueButton>(story_comp,
                                                                   Display::get_width()/2 + 220 + 40,
                                                                   Display::get_height()/2 + 180 + 32);
  if (globals::developer_mode)
  {
    skip_button = gui_manager->create<StoryScreenSkipButton>(story_comp,
                                                             Display::get_width() - 4,
                                                             Display::get_height() - 26);
  }
  layout_buttons();
}

StoryScreen::~StoryScreen()
{
}

StoryScreenComponent::StoryScreenComponent (pingus::worldmap::WorldmapStory *arg_story, bool credits) :
  background(),
  blackboard(),
  display_text(),
  time_passed(),
  page_displayed_completly(),
  story(arg_story),
  pages(),
  page_surface(),
  current_page(),
  m_credits(credits),
  m_split(false)
{
#ifdef __3DS__
  m_split = n3ds::split_screen_available();
#endif
  page_displayed_completly = false;
  time_passed  = 0;
  pages = story->get_pages();

  current_page = pages.back();
  page_surface = Sprite(current_page.image);

  background = Sprite("core/menu/wood");
  blackboard = Sprite("core/menu/blackboard");
}

void
StoryScreenComponent::draw (DrawingContext& gc)
{
  if (m_split)
  {
    // one tall blackboard over both screens
    draw_split_wood(gc, background);
    draw_split_blackboard(gc, blackboard);

    int const w = gc.get_width();
    int const h = gc.get_height();

    // top screen: the title and the picture, enlarged as far as it fits
    // inside the blackboard's frame (at most 2x; its texture keeps the full
    // resolution, see tools/3ds/make-romfs.sh)
    gc.print_center(pingus::fonts::chalk_large, Vector2i(w/2, 50), story->get_title());
    float const max_w = 640.0f;  // x 80..720, inside the frame
    float const max_h = 340.0f;  // y 110..450, below the title
    float const scale = std::min({ 2.0f,
                                   max_w / static_cast<float>(std::max(1, page_surface.get_width())),
                                   max_h / static_cast<float>(std::max(1, page_surface.get_height())) });
    int const pw = static_cast<int>(static_cast<float>(page_surface.get_width()) * scale);
    int const ph = static_cast<int>(static_cast<float>(page_surface.get_height()) * scale);
    int const px = w/2 - pw/2;
    int const py = 110 + (static_cast<int>(max_h) - ph) / 2;
    gc.draw_region(page_surface,
                   Rect(0, 0, page_surface.get_width(), page_surface.get_height()),
                   Rect(px, py, px + pw, py + ph));

    // bottom screen: the text (the buttons are GUI components)
    gc.print_left(pingus::fonts::chalk_normal, Vector2i(w/2 - 280, h + 50), display_text);
    return;
  }

  // Paint the background wood panel
  for(int y = 0; y < gc.get_height(); y += background.get_height())
    for(int x = 0; x < gc.get_width(); x += background.get_width())
      gc.draw(background, Vector2i(x, y));

  gc.draw(blackboard, Vector2i(gc.get_width()/2, gc.get_height()/2));

  gc.print_center(pingus::fonts::chalk_large,
                  Vector2i(gc.get_width()/2, gc.get_height()/2 - 200),
                  story->get_title());
  gc.draw(page_surface, Vector2i(gc.get_width()/2, gc.get_height()/2 - 65));

  gc.print_left(pingus::fonts::chalk_normal,
                Vector2i(gc.get_width()/2  - 280,
                         gc.get_height()/2 + 35),
                display_text);
}

void
StoryScreenComponent::update(float delta)
{
  time_passed += delta;

  if (!page_displayed_completly)
  {
    std::string::size_type len = static_cast<std::string::size_type>(20.0f * time_passed);
    std::string::size_type text_len = strut::utf8::length(current_page.text);

    display_text = strut::utf8::substr(current_page.text, 0, std::min(text_len, len));

    if (text_len < len)
    {
      page_displayed_completly = true;
    }
  }
}

void
StoryScreen::on_fast_forward_press()
{
  story_comp->next_text();
}

void
StoryScreen::on_escape_press()
{
  ScreenManager::instance()->pop_screen();
}

void
StoryScreen::on_startup()
{
  // FIXME: Load the song from the WorldmapStory
  pingus::sound::PingusSound::play_music(story_comp->get_story()->get_music(), .7f);
}

void StoryScreenComponent::skip_story()
{
  page_displayed_completly = true;
  while (pages.size() > 1)
    pages.pop_back();
  next_text();
}

void
StoryScreenComponent::next_text()
{
  if (!page_displayed_completly)
  {
    page_displayed_completly = true;
    display_text = current_page.text;
  }
  else
  {
    pages.pop_back();
    if (!pages.empty())
    {
      current_page = pages.back();
      page_surface = Sprite(current_page.image);
      display_text = "";
      time_passed = 0;
      page_displayed_completly = false;
    }
    else
    {
      if (m_credits)
      {
        ScreenManager::instance()->replace_screen
          (std::make_shared<Credits>(Pathname("credits/pingus.credits", Pathname::DATA_PATH)));
      }
      else
      {
        ScreenManager::instance()->pop_screen();
      }
    }
  }
}

void
StoryScreen::resize(Size const& size_)
{
  GUIScreen::resize(size_);
  layout_buttons();
}

void
StoryScreen::layout_buttons()
{
  bool split = false;
#ifdef __3DS__
  split = n3ds::split_screen_available();
#endif

  if (split)
  {
    // bottom-right corner of the touch screen (the area below the screen);
    // the continue button is drawn at 2x there
    continue_button->set_pos(size.width()/2 + 320 - 20 - 63 * 2,
                             2 * size.height() - 40 - 25 * 2);
    if (skip_button)
      skip_button->set_pos(size.width()/2 + 310, size.height() + 30);
    return;
  }

  continue_button->set_pos(size.width()/2 + 220 + 40,
                           size.height()/2 + 180 +32);
  if (skip_button)
    skip_button->set_pos(size.width()  - 4,
                         size.height() - 26);
}

} // namespace pingus

/* EOF */
