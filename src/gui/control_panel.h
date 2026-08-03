#pragma once

#include "../utils/vector3d.h"
#include <QWidget>
#include <QVector>
#include <vector>

QT_BEGIN_NAMESPACE
class QPushButton;
class QSlider;
class QComboBox;
class QLabel;
class QDoubleSpinBox;
class QVBoxLayout;
class QGroupBox;
QT_END_NAMESPACE

class ControlPanel : public QWidget {
    Q_OBJECT
    
public:
    ControlPanel(QWidget* parent = nullptr);
    ~ControlPanel();
    
    // Set planet list
    void setPlanetList(const std::vector<std::string>& planets);
    
    // Set selected planet
    void setSelectedPlanet(int index);
    
    // Get selected planet index
    int getSelectedPlanetIndex() const;
    
    // Get planet count
    size_t getPlanetCount() const;
    
    // Set planet position
    void setPlanetPosition(int index, const Vector3D& position);
    
    // Set simulation time
    void setSimulationTime(double time);
    
    // Set total energy
    void setTotalEnergy(double energy);
    
    // Set total momentum
    void setTotalMomentum(double momentum);
    
    // Set time scale
    void setTimeScale(double scale);
    
    // Set camera mode
    void setCameraMode(int mode);
    
    // Set play/pause state
    void setPlayPauseState(bool isPlaying);
    
signals:
    void playPauseToggled(bool checked);
    void resetClicked();
    void timeScaleChanged(double value);
    void cameraModeChanged(int index);
    void planetSelected(int index);
    void simulationSpeedChanged(int value);
    
private slots:
    void onPlayPauseClicked();
    void onResetClicked();
    void onTimeScaleChanged(double value);
    void onCameraModeChanged(int index);
    void onPlanetSelected(int index);
    void onSimulationSpeedChanged(int value);
    
private:
    // UI elements
    QPushButton* playPauseButton;
    QPushButton* resetButton;
    QSlider* simulationSpeedSlider;
    QDoubleSpinBox* timeScaleSpinBox;
    QComboBox* cameraModeComboBox;
    QComboBox* planetComboBox;
    
    // Labels for statistics
    QLabel* timeLabel;
    QLabel* energyLabel;
    QLabel* momentumLabel;
    QLabel* timeScaleLabel;
    
    // Layout
    QVBoxLayout* mainLayout;
    
    // Planet data
    std::vector<std::string> planetNames;
    
    // Create UI
    void createUI();
    
    // Update planet info display
    void updatePlanetInfo();
};
