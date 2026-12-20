// Copyright 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_QUICKSEARCH_RESUME_CHOICE_VIEW_H_
#define CUTEFISH_SHELL_QUICKSEARCH_RESUME_CHOICE_VIEW_H_

#include <array>
#include <functional>
#include <string>

#include "shell/quicksearch/agent_resume.h"
#include "ui/view.h"

namespace cutefish::ui {
class CheckBox;
class Label;
struct KeyEvent;
} // namespace cutefish::ui

namespace cutefish::shell {

class ResumeChoiceRow;

// Asks whether a conversation opens in the agent's app or in a terminal,
// and whether to remember that for the agent.
class ResumeChoiceView : public ui::View
{
public:
    // A heading, the two choices and the box that remembers.
    static constexpr int kRows = 4;

    ResumeChoiceView();
    ~ResumeChoiceView() override;

    // The app first, selected; the box clear. The texts follow the language
    // each time.
    void ask(const std::string &appName, const std::string &appIcon);

    // 0 for the app, 1 for the terminal.
    int current() const { return m_current; }
    void select(int index);
    void choose(int index);
    bool remembers() const;

    // Up and Down pick, Return opens, Space ticks the box.
    bool handleKey(const ui::KeyEvent &event);

    std::function<void(ResumeTarget target, bool remember)> onChosen;

protected:
    void layout() override;

private:
    ui::Label *m_heading;
    std::array<ResumeChoiceRow *, 2> m_rows;
    ui::CheckBox *m_remember;
    int m_current = 0;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_QUICKSEARCH_RESUME_CHOICE_VIEW_H_
