// The home menu a Menu tap opens, as in every sndstation app (cathrotic's is
// the model, b-rolla's the same): a list over the screen, Return first and
// Quit last. Font opens the Font list (third_party/fux-fonts). Up and Down
// move round it, A (East) does the row, B (South) closes it, and another Menu
// tap closes it too. Holding Menu still quits from anywhere. No SDL or
// sndstation types.
#pragma once

namespace lxrapp {

class HomeMenu {
public:
	enum Item { Return, Font, Quit, ITEMS };
	enum Key { Up, Down, Do, Back };
	// What the app is asked to do once a key is taken.
	enum Action { None, OpenFont, Exit };

	static constexpr const char* label(int item) {
		return item == Return ? "Return" : item == Font ? "Font" : "Quit";
	}

	bool open() const { return open_; }
	int row() const { return row_; }

	// A Menu tap: opens it on Return, or closes it.
	void tap() {
		open_ = !open_;
		row_ = Return;
	}

	Action key(Key k) {
		if (!open_) return None;
		switch (k) {
		case Up: row_ = (row_ + ITEMS - 1) % ITEMS; return None;
		case Down: row_ = (row_ + 1) % ITEMS; return None;
		case Back: open_ = false; return None;
		case Do:
			open_ = false;
			return row_ == Font ? OpenFont : row_ == Quit ? Exit : None;
		}
		return None;
	}

private:
	bool open_ = false;
	int row_ = Return;
};

} // namespace lxrapp
