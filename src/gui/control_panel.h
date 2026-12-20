#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.

#include <QWidget>

#include <string>
#include <vector>

QT_BEGIN_NAMESPACE
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
QT_END_NAMESPACE

// Side panel: playback, speed, camera mode, body selection and
// live statistics. Speed is a logarithmic slider in simulated
// days per real second, from 0.01 to 365.
class ControlPanel : public QWidget {
    Q_OBJECT
public:
    explicit ControlPanel(QWidget* parent = nullptr);

    void setBodyNames(const std::vector<std::string>& names);
    int selectedBodyIndex() const;
    void setSelectedBody(int index);
    void setCameraModeIndex(int index);
    int cameraModeIndex() const;
    double daysPerSecond() const;
    // Step the logarithmic speed slider (gamepad menu / keys).
    void adjustSpeedSteps(int steps);
    bool isPlaying() const { return playing_; }
    void setPlaying(bool playing);

    void setDateText(const std::string& text);
    void setStatsText(const std::string& text);
    void setBodyInfoText(const std::string& text);
    void setDeviceText(const std::string& text);

signals:
    void playPauseChanged(bool playing);
    void resetClicked();
    void speedChanged(double daysPerSecond);
    void cameraModeChanged(int index);
    void bodySelected(int index);

private:
    void updateSpeedLabel();

    QPushButton* playPauseButton_ = nullptr;
    QSlider* speedSlider_ = nullptr;
    QLabel* speedLabel_ = nullptr;
    QComboBox* cameraCombo_ = nullptr;
    QComboBox* bodyCombo_ = nullptr;
    QLabel* dateLabel_ = nullptr;
    QLabel* statsLabel_ = nullptr;
    QLabel* bodyInfoLabel_ = nullptr;
    QLabel* deviceLabel_ = nullptr;
    bool playing_ = true;
};
