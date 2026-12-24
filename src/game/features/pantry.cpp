// The pantry: food, treats and boosts (Documentation/Economy/Overhaul_plan.md, section 5.1). Light upkeep.
//
//  - The cat eats one meal a day by itself: kibble from the pantry, at the first wake from balance::kMealMinute.
//    A reminder comes when kPantryLowMeals are left. If the pantry is empty at mealtime the cat is hungry (a sad face,
//    and its mood stat drops by kHungryMoodPenalty) until it eats: buying kibble feeds it straight away. Never its
//    health or streaks. A kitten (its first week) needs no food, and nor does a cat while you are away.
//  - A fish dinner or a feast is served by hand, one special meal a day, instead of the day's kibble or after it:
//    + mood that day, and a feast also + boss damage.
//  - Treats: catnip and a ball of yarn give bond, a sardine + mood today. Any number a day.
//  - Boosts, one a day: focus tea (+ XP from focus sessions), boss bait (+ boss damage), a lucky charm (+ gift chance).
//
// The pantry's things are catalogue entries (features/catalog.cpp) held up to their stack; the day's meal, boost and
// mood bonus are kept in its DayLog. Food and treats can be undone; a boost can't, because what it earns is worked
// out with it (an undo of a boosted reward pays back the boosted amount, which needs the boost to stay).
#include "game/game.hpp"

namespace pet {

static int kibble_item() {
  static const int item = find_catalog_entry("food_kibble");
  return item;
}

// A new cat comes with a week of kibble. So does a cat from a save made before the pantry existed (save.cpp).
void Game::start_pantry() {
  if (state.pantry_started) return;
  state.pantry_started = true;
  for (int i = 0; i < balance::kStartKibble; i++) give_item(kibble_item());
}

int Game::meals_left() const {
  return owned_count(kibble_item());
}

bool Game::fed_today(Time now) const {
  return day(day_of(now)).fed != DayLog::kNotFed;
}

bool Game::hungry(Time now) const {
  const DayLog& today = day(day_of(now));
  return today.hungry && today.fed == DayLog::kNotFed;
}

Effect Game::boost_today(Time now) const {
  return day(day_of(now)).boost;
}

// A kitten needs no food, and nor does a cat while you are away.
static bool needs_food(const Game& game, int d) {
  return game.life_stage_on(d) != LifeStage::Kitten && !game.away(d);
}

// Eats one kibble for the day's meal; false if there is none.
static bool eat_kibble(Game& game, DayLog& today) {
  if (game.state.room.owned[kibble_item()] == 0) return false;
  game.state.room.owned[kibble_item()]--;
  today.fed = DayLog::kFedKibble;
  return true;
}

// Mealtime: the first tick from kMealMinute eats the day's kibble, or finds the pantry empty. Buying kibble while
// hungry feeds the cat at the next tick.
void Game::tick_meals(Time now) {
  int d = day_of(now);
  if (day_minute(now) < balance::kMealMinute || !needs_food(*this, d)) return;
  if (day(d).fed != DayLog::kNotFed) return;
  DayLog& today = edit_day(d);
  if (eat_kibble(*this, today)) {
    emit(EventType::Ate, meals_left());
    if (meals_left() <= balance::kPantryLowMeals) emit(EventType::PantryLow, meals_left());
    needs_save = true;
  } else if (!today.hungry) {
    today.hungry = true;
    emit(EventType::Hungry);
    needs_save = true;
  }
}

std::string Game::why_not_use(int item, Time now) const {
  if (item < 0 || item >= kCatalogCount || !is_consumable(kCatalog[item].kind)) return "That can't be used";
  if (!owns_item(item)) return "None left";
  const DayLog& today = day(day_of(now));
  switch (kCatalog[item].effect) {
  case Effect::Kibble:
    return today.fed != DayLog::kNotFed ? "The cat has eaten today" : "";
  case Effect::FishDinner:
  case Effect::Feast:
    return today.special_meal != Effect::None ? "One special meal a day" : "";
  case Effect::FocusTea:
  case Effect::BossBait:
  case Effect::LuckyCharm:
    return today.boost != Effect::None ? "One boost a day" : "";
  default:
    return "";
  }
}

bool Game::use_item(int item, Time now) {
  tick(now);
  if (!why_not_use(item, now).empty()) return false;
  DayLog& today = edit_day(day_of(now));
  Effect effect = kCatalog[item].effect;
  state.room.owned[item]--;
  switch (effect) {
  case Effect::Kibble:
    today.fed = DayLog::kFedKibble;
    break;
  case Effect::FishDinner:
  case Effect::Feast:
    today.special_meal = effect;
    today.mood_bonus += balance::kSpecialMealMood;
    if (today.fed == DayLog::kNotFed) today.fed = DayLog::kFedSpecial; // instead of the day's kibble
    break;
  case Effect::Catnip:
    state.bond += balance::kCatnipBond;
    break;
  case Effect::Sardine:
    today.mood_bonus += balance::kSardineMood;
    break;
  case Effect::Yarn:
    state.bond += balance::kYarnBond;
    break;
  case Effect::FocusTea:
  case Effect::BossBait:
  case Effect::LuckyCharm:
    today.boost = effect;
    break;
  case Effect::None:
    break;
  }
  emit(EventType::ItemUsed, item, kCatalog[item].name);
  needs_save = true;
  return true;
}

// Exactly undoes use_item() for kibble, a fish dinner and treats, straight after it (the Undo toast). A feast and the
// boosts can't be undone: what is earned while they last is worked out with them.
void Game::undo_use(int item, Time now) {
  tick(now);
  if (item < 0 || item >= kCatalogCount || state.room.owned[item] >= kCatalog[item].stack) return;
  DayLog& today = edit_day(day_of(now));
  switch (kCatalog[item].effect) {
  case Effect::Kibble:
    if (today.fed != DayLog::kFedKibble) return;
    today.fed = DayLog::kNotFed; // past mealtime the next tick eats from the pantry again
    break;
  case Effect::FishDinner:
    if (today.special_meal != Effect::FishDinner) return;
    today.special_meal = Effect::None;
    today.mood_bonus -= balance::kSpecialMealMood;
    if (today.fed == DayLog::kFedSpecial) today.fed = DayLog::kNotFed;
    break;
  case Effect::Catnip:
    state.bond = std::max(0, state.bond - balance::kCatnipBond);
    break;
  case Effect::Sardine:
    if (today.mood_bonus < balance::kSardineMood) return;
    today.mood_bonus -= balance::kSardineMood;
    break;
  case Effect::Yarn:
    state.bond = std::max(0, state.bond - balance::kYarnBond);
    break;
  default:
    return; // a feast and the boosts can't be undone
  }
  state.room.owned[item]++;
  needs_save = true;
}

// A payout on a day with a feast or a boost: more boss damage (feast, boss bait), more XP from focus sessions (focus
// tea). Positive and negative (an undo) alike, so an undo pays back exactly what was paid.
Payout Game::boosted(int d, Source source, Payout payout) const {
  const DayLog& log = day(d);
  int damage_percent = 100;
  if (log.special_meal == Effect::Feast) damage_percent += balance::kFeastDamagePercent;
  if (log.boost == Effect::BossBait) damage_percent += balance::kBossBaitDamagePercent;
  payout.damage = payout.damage * damage_percent / 100;
  bool focus = source == Source::FocusRound || source == Source::FocusTask;
  if (focus && log.boost == Effect::FocusTea) payout.xp = payout.xp * (100 + balance::kFocusTeaXpPercent) / 100;
  return payout;
}

} // namespace pet
