#pragma once

#include "../utils/vector3d.h"
#include "../utils/matrix4x4.h"
#include <string>

enum class CameraMode {
    TOP_DOWN,    // Look down on the solar system from above
    FOLLOW,      // Follow a specific planet
    FREE,        // Free camera with keyboard/mouse control
    FIRST_PERSON // First-person view from a planet
};

class Camera {
public:
    // Constructor
    Camera();
    
    // Update camera based on mode and input
    void update(double dt);
    
    // Set camera mode
    void setMode(CameraMode mode);
    
    // Get camera mode
    CameraMode getMode() const;
    
    // Set target to follow (for FOLLOW mode)
    void setTarget(const Vector3D& targetPosition, const Vector3D& targetVelocity);
    
    // Get view matrix
    Matrix4x4 getViewMatrix() const;
    
    // Get projection matrix
    Matrix4x4 getProjectionMatrix() const;
    
    // Get combined view-projection matrix
    Matrix4x4 getViewProjectionMatrix() const;
    
    // Get camera position
    Vector3D getPosition() const;
    
    // Get camera direction
    Vector3D getDirection() const;
    
    // Get camera up vector
    Vector3D getUp() const;
    
    // Set camera position
    void setPosition(const Vector3D& position);
    
    // Set camera direction
    void setDirection(const Vector3D& direction);
    
    // Set camera up vector
    void setUp(const Vector3D& up);
    
    // Set field of view
    void setFov(double fov);
    
    // Set aspect ratio
    void setAspectRatio(double aspect);
    
    // Set near and far clipping planes
    void setClippingPlanes(double near, double far);
    
    // Move camera (for FREE mode)
    void moveForward(double amount);
    void moveBackward(double amount);
    void moveLeft(double amount);
    void moveRight(double amount);
    void moveUp(double amount);
    void moveDown(double amount);
    
    // Rotate camera (for FREE mode)
    void rotateYaw(double angle);
    void rotatePitch(double angle);
    
    // Set rotation angles
    void setYaw(double yaw);
    void setPitch(double pitch);
    
    // Get rotation angles
    double getYaw() const;
    double getPitch() const;
    
    // Set distance for follow camera
    void setFollowDistance(double distance);
    
    // Set height for top-down camera
    void setTopDownHeight(double height);
    
    // Reset camera to default position
    void reset();
    
private:
    CameraMode mode;
    Vector3D position;
    Vector3D direction;
    Vector3D up;
    Vector3D right;
    
    // For follow mode
    Vector3D targetPosition;
    Vector3D targetVelocity;
    double followDistance;
    double followHeight;
    
    // For free mode
    double yaw;      // Rotation around Y axis
    double pitch;    // Rotation around X axis
    
    // Projection settings
    double fov;
    double aspectRatio;
    double nearPlane;
    double farPlane;
    
    // For top-down mode
    double topDownHeight;
    
    // Update camera vectors based on yaw and pitch
    void updateVectors();
    
    // Calculate ideal position for follow mode
    Vector3D calculateFollowPosition() const;
    
    // Calculate ideal position for top-down mode
    Vector3D calculateTopDownPosition() const;
};
