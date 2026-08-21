#pragma once

#include <QDialog>

class QLabel;

// Reached from the Settings dialog. Shows the version, what the app does, and
// the credits the bundled icon set requires.
class AboutDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);

private:
    // Re-renders everything that depends on the active theme. Only safe once
    // the constructor has created every label it touches.
    void refreshTheming() const;
    void refreshLogo() const;
    void refreshBlurb() const;

    QLabel* m_logo = nullptr;
    QLabel* m_blurb = nullptr;
    QLabel* m_credits = nullptr;
};
