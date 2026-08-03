#include "control_panel.h"
#include <QPushButton>
#include <QSlider>
#include <QComboBox>
#include <QLabel>
#include <QDoubleSpinBox>
#include <QVBoxLayout>
#include <QGroupBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QStringList>
#include <cmath>

ControlPanel::ControlPanel(QWidget* parent) : QWidget(parent) {
    createUI();
}

ControlPanel::~ControlPanel() {
}

void ControlPanel::createUI() {
    mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 10);
    mainLayout->setSpacing(10);
    
    // Simulation Control Group
    QGroupBox* simulationGroup = new QGroupBox("Simulation Control", this);
    QVBoxLayout* simulationLayout = new QVBoxLayout(simulationGroup);
    
    playPauseButton = new QPushButton("Play", this);
    playPauseButton->setCheckable(true);
    playPauseButton->setChecked(true);
    
    resetButton = new QPushButton("Reset", this);
    
    simulationLayout->addWidget(playPauseButton);
    simulationLayout->addWidget(resetButton);
    
    // Simulation Speed Control
    QGroupBox* speedGroup = new QGroupBox("Simulation Speed", this);
    QFormLayout* speedLayout = new QFormLayout(speedGroup);
    
    simulationSpeedSlider = new QSlider(Qt::Horizontal, this);
    simulationSpeedSlider->setRange(0, 100);
    simulationSpeedSlider->setValue(50); // Middle value
    
    timeScaleSpinBox = new QDoubleSpinBox(this);
    timeScaleSpinBox->setRange(0.1, 10.0);
    timeScaleSpinBox->setValue(1.0);
    timeScaleSpinBox->setSingleStep(0.1);
    
    speedLayout->addRow("Speed:", simulationSpeedSlider);
    speedLayout->addRow("Time Scale:", timeScaleSpinBox);
    
    // Camera Control
    QGroupBox* cameraGroup = new QGroupBox("Camera", this);
    QFormLayout* cameraLayout = new QFormLayout(cameraGroup);
    
    cameraModeComboBox = new QComboBox(this);
    cameraModeComboBox->addItem("Top-Down");
    cameraModeComboBox->addItem("Follow");
    cameraModeComboBox->addItem("Free");
    cameraModeComboBox->addItem("First Person");
    
    planetComboBox = new QComboBox(this);
    
    cameraLayout->addRow("Mode:", cameraModeComboBox);
    cameraLayout->addRow("Target:", planetComboBox);
    
    // Statistics Display
    QGroupBox* statsGroup = new QGroupBox("Statistics", this);
    QFormLayout* statsLayout = new QFormLayout(statsGroup);
    
    timeLabel = new QLabel("Time: 0.00 years", this);
    energyLabel = new QLabel("Energy: 0.00e0 J", this);
    momentumLabel = new QLabel("Momentum: 0.00e0 kg·m/s", this);
    timeScaleLabel = new QLabel("Time Scale: 1.0x", this);
    
    statsLayout->addRow("Simulation Time:", timeLabel);
    statsLayout->addRow("Total Energy:", energyLabel);
    statsLayout->addRow("Total Momentum:", momentumLabel);
    statsLayout->addRow("Current Speed:", timeScaleLabel);
    
    // Add all groups to main layout
    mainLayout->addWidget(simulationGroup);
    mainLayout->addWidget(speedGroup);
    mainLayout->addWidget(cameraGroup);
    mainLayout->addWidget(statsGroup);
    mainLayout->addStretch();
    
    // Connect signals
    connect(playPauseButton, &QPushButton::clicked, this, &ControlPanel::onPlayPauseClicked);
    connect(resetButton, &QPushButton::clicked, this, &ControlPanel::onResetClicked);
    connect(timeScaleSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), 
            this, &ControlPanel::onTimeScaleChanged);
    connect(simulationSpeedSlider, &QSlider::valueChanged, 
            this, &ControlPanel::onSimulationSpeedChanged);
    connect(cameraModeComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), 
            this, &ControlPanel::onCameraModeChanged);
    connect(planetComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged), 
            this, &ControlPanel::onPlanetSelected);
}

void ControlPanel::setPlanetList(const std::vector<std::string>& planets) {
    planetNames = planets;
    planetComboBox->clear();
    
    for (const auto& planet : planets) {
        planetComboBox->addItem(QString::fromStdString(planet));
    }
    
    updatePlanetInfo();
}

void ControlPanel::setSelectedPlanet(int index) {
    if (index >= 0 && index < planetComboBox->count()) {
        planetComboBox->setCurrentIndex(index);
    }
}

int ControlPanel::getSelectedPlanetIndex() const {
    return planetComboBox->currentIndex();
}

size_t ControlPanel::getPlanetCount() const {
    return planetNames.size();
}

void ControlPanel::setPlanetPosition(int index, const Vector3D& position) {
    // In a real implementation, this would update the planet's position display
    // For now, we'll just store the information
}

void ControlPanel::setSimulationTime(double time) {
    // Convert seconds to years for display
    double years = time / (60 * 60 * 24 * 365.25);
    timeLabel->setText(QString("Time: %1 years").arg(years, 0, 'f', 2));
}

void ControlPanel::setTotalEnergy(double energy) {
    energyLabel->setText(QString("Energy: %1 J").arg(energy, 0, 'e', 2));
}

void ControlPanel::setTotalMomentum(double momentum) {
    momentumLabel->setText(QString("Momentum: %1 kg·m/s").arg(momentum, 0, 'e', 2));
}

void ControlPanel::setTimeScale(double scale) {
    timeScaleLabel->setText(QString("Time Scale: %1x").arg(scale, 0, 'f', 2));
    timeScaleSpinBox->setValue(scale);
}

void ControlPanel::setCameraMode(int mode) {
    cameraModeComboBox->setCurrentIndex(mode);
}

void ControlPanel::setPlayPauseState(bool isPlaying) {
    playPauseButton->setChecked(isPlaying);
    playPauseButton->setText(isPlaying ? "Pause" : "Play");
}

void ControlPanel::onPlayPauseClicked() {
    bool isPlaying = playPauseButton->isChecked();
    playPauseButton->setText(isPlaying ? "Pause" : "Play");
    emit playPauseToggled(isPlaying);
}

void ControlPanel::onResetClicked() {
    emit resetClicked();
}

void ControlPanel::onTimeScaleChanged(double value) {
    emit timeScaleChanged(value);
}

void ControlPanel::onCameraModeChanged(int index) {
    emit cameraModeChanged(index);
}

void ControlPanel::onPlanetSelected(int index) {
    emit planetSelected(index);
}

void ControlPanel::onSimulationSpeedChanged(int value) {
    emit simulationSpeedChanged(value);
}

void ControlPanel::updatePlanetInfo() {
    // Update planet information display
    // In a real implementation, this would show detailed info about the selected planet
}
