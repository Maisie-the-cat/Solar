// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#include "control_panel.h"

#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace {
// Slider 0..100 maps log10(days/sec) from -2 (0.01) to ~2.56 (365).
double sliderToDaysPerSecond(int value) {
    return std::pow(10.0, -2.0 + value * (4.5623 / 100.0));
}
}  // namespace

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);

    auto* playbackBox = new QGroupBox(tr("Playback"), this);
    auto* playbackLayout = new QVBoxLayout(playbackBox);
    playPauseButton_ = new QPushButton(tr("Pause"), playbackBox);
    auto* resetButton = new QPushButton(tr("Reset to epoch"), playbackBox);
    speedLabel_ = new QLabel(playbackBox);
    speedSlider_ = new QSlider(Qt::Horizontal, playbackBox);
    speedSlider_->setRange(0, 100);
    speedSlider_->setValue(44);  // ~1 day per second
    playbackLayout->addWidget(playPauseButton_);
    playbackLayout->addWidget(resetButton);
    playbackLayout->addWidget(new QLabel(tr("Simulation speed"), playbackBox));
    playbackLayout->addWidget(speedSlider_);
    playbackLayout->addWidget(speedLabel_);
    layout->addWidget(playbackBox);

    auto* cameraBox = new QGroupBox(tr("Camera"), this);
    auto* cameraLayout = new QVBoxLayout(cameraBox);
    cameraCombo_ = new QComboBox(cameraBox);
    cameraCombo_->addItems({tr("Orbit"), tr("Follow body"), tr("Top-down")});
    bodyCombo_ = new QComboBox(cameraBox);
    cameraLayout->addWidget(new QLabel(tr("Mode"), cameraBox));
    cameraLayout->addWidget(cameraCombo_);
    cameraLayout->addWidget(new QLabel(tr("Body"), cameraBox));
    cameraLayout->addWidget(bodyCombo_);
    layout->addWidget(cameraBox);

    auto* infoBox = new QGroupBox(tr("Simulation"), this);
    auto* infoLayout = new QVBoxLayout(infoBox);
    dateLabel_ = new QLabel(infoBox);
    statsLabel_ = new QLabel(infoBox);
    bodyInfoLabel_ = new QLabel(infoBox);
    // Qt parent ownership: infoBox owns the layout and labels.
    dateLabel_->setWordWrap(true);
    dateLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoLayout->addWidget(dateLabel_);
    statsLabel_->setWordWrap(true);
    statsLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoLayout->addWidget(statsLabel_);
    bodyInfoLabel_->setWordWrap(true);
    bodyInfoLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    infoLayout->addWidget(bodyInfoLabel_);
    layout->addWidget(infoBox);

    auto* help = new QLabel(
        tr("Drag to orbit, mouse wheel to zoom.\n"
           "Space: play/pause    R: reset\n"
           "Gamepad / Steam Deck: left stick orbits, right stick "
           "pans, triggers zoom, A follow, B back, X moons, "
           "Y trails, LB/RB cycle bodies, Start pause, D-pad "
           "menus (Help \u2192 Gamepad Controls).\n"
           "Positions are to scale; body sizes are exaggerated "
           "so planets are visible (see README)."),
        this);
    help->setWordWrap(true);
    layout->addWidget(help);

    deviceLabel_ = new QLabel(this);
    deviceLabel_->setWordWrap(true);
    layout->addWidget(deviceLabel_);
    layout->addStretch(1);
    setMinimumWidth(280);
    setMaximumWidth(340);

    connect(playPauseButton_, &QPushButton::clicked, this, [this] {
        setPlaying(!playing_);
        emit playPauseChanged(playing_);
    });
    connect(resetButton, &QPushButton::clicked, this,
            &ControlPanel::resetClicked);
    connect(speedSlider_, &QSlider::valueChanged, this, [this](int) {
        updateSpeedLabel();
        emit speedChanged(daysPerSecond());
    });
    connect(cameraCombo_, &QComboBox::currentIndexChanged, this,
            &ControlPanel::cameraModeChanged);
    connect(bodyCombo_, &QComboBox::currentIndexChanged, this,
            &ControlPanel::bodySelected);
    updateSpeedLabel();
}

void ControlPanel::updateSpeedLabel() {
    const double dps = daysPerSecond();
    speedLabel_->setText(
        dps < 1.0
            ? tr("%1 hours / second").arg(dps * 24.0, 0, 'f', 2)
            : tr("%1 days / second").arg(dps, 0, 'f', dps < 10 ? 2 : 0));
}

void ControlPanel::setBodyNames(const std::vector<std::string>& names) {
    bodyCombo_->clear();
    for (const std::string& name : names) {
        bodyCombo_->addItem(QString::fromStdString(name));
    }
    // Default selection: Earth (index 3: Sun, Mercury, Venus, Earth).
    if (bodyCombo_->count() > 3) bodyCombo_->setCurrentIndex(3);
}

int ControlPanel::selectedBodyIndex() const {
    return bodyCombo_->currentIndex();
}

void ControlPanel::setSelectedBody(int index) {
    if (index >= 0 && index < bodyCombo_->count())
        bodyCombo_->setCurrentIndex(index);
}

void ControlPanel::setCameraModeIndex(int index) {
    if (index >= 0 && index < cameraCombo_->count())
        cameraCombo_->setCurrentIndex(index);
}

int ControlPanel::cameraModeIndex() const {
    return cameraCombo_->currentIndex();
}

double ControlPanel::daysPerSecond() const {
    return sliderToDaysPerSecond(speedSlider_->value());
}

void ControlPanel::setPlaying(bool playing) {
    playing_ = playing;
    playPauseButton_->setText(playing ? tr("Pause") : tr("Play"));
}

void ControlPanel::setDateText(const std::string& text) {
    dateLabel_->setText(QString::fromStdString(text));
}
void ControlPanel::setStatsText(const std::string& text) {
    statsLabel_->setText(QString::fromStdString(text));
}
void ControlPanel::setBodyInfoText(const std::string& text) {
    bodyInfoLabel_->setText(QString::fromStdString(text));
}
void ControlPanel::setDeviceText(const std::string& text) {
    deviceLabel_->setText(QString::fromStdString(text));
}

void ControlPanel::adjustSpeedSteps(int steps) {
    speedSlider_->setValue(
        std::clamp(speedSlider_->value() + steps, 0, 100));
}
