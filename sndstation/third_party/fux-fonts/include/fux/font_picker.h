// The Font list an app's menu opens: Atkinson first, then every family
// scan() found, the one in use marked. Up and Down move (and wrap), A (East)
// picks, B (South) closes. The row under the cursor is shown in its own face
// under the list, so a person sees a family before picking it.
//
// The app opens it from its menu, sends it keys while it is open, and on
// Chose saves and applies chosen() (fonts.h). draw() covers the screen.
#pragma once

#include <fux/fonts.h>

#include <memory>
#include <string>
#include <vector>

struct SDL_Renderer;

namespace fux::fonts {

class Picker {
  public:
    enum class Key { Up, Down, Do, Back };
    enum class Action { None, Chose, Closed };

    static constexpr int kRows = 6;  // rows shown at once

    Picker();
    Picker(const Picker&) = delete;
    Picker& operator=(const Picker&) = delete;
    ~Picker();

    // Opens on the family in use (`current`, "" for Atkinson).
    void open(std::vector<Family> families, const std::string& current);
    void close();
    bool isOpen() const { return m_open; }

    Action key(Key k);

    int row() const { return m_row; }
    int top() const { return m_top; }
    int count() const { return int(m_families.size()); }
    const Family& at(int i) const { return m_families[size_t(i)]; }
    const Family& chosen() const { return m_families[size_t(m_row)]; }
    const std::string& current() const { return m_current; }

    void draw(SDL_Renderer* r);
    // After draw(): the highlighted family's sample line is drawn whole, within the panel.
    bool previewFits() const;

  private:
    void dropPreview();

    std::vector<Family> m_families;
    std::string m_current;
    int m_row = 0;
    int m_top = 0;
    bool m_open = false;

    // The sample line in the highlighted family's face.
    struct Preview;
    std::unique_ptr<Preview> m_preview;
};

}  // namespace fux::fonts
