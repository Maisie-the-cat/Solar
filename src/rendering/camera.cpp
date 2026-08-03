#include "camera.h"
#include <cmath>
#include <algorithm>

Camera::Camera() {
    reset();
}

void Camera::reset() {
    mode = CameraMode::TOP_DOWN;
    position = Vector3D(0, 0, 100 * PlanetaryData::AU); // 100 AU above ecliptic
    direction = Vector3D(0, 0, -1);
    up = Vector3D(0, 1, 0);
    right = Vector3D(1, 0, 0);
    
    targetPosition = Vector3D::zero();
    targetVelocity = Vector3D::zero();
    followDistance = 5 * PlanetaryData::AU;
    followHeight = 2 * PlanetaryData::AU;
    
    yaw = -90.0; // Look along negative Z by default
    pitch = 0.0;
    
    fov = 45.0; // degrees
    aspectRatio = 16.0 / 9.0;
    nearPlane = 0.1 * PlanetaryData::AU;
    farPlane = 1000 * PlanetaryData::AU;
    
    topDownHeight = 100 * PlanetaryData::AU;
    
    updateVectors();
}

void Camera::update(double dt) {
    switch (mode) {
        case CameraMode::TOP_DOWN:
            position = calculateTopDownPosition();
            direction = Vector3D(0, 0, -1);
            break;
            
        case CameraMode::FOLLOW:
            position = calculateFollowPosition();
            direction = (targetPosition - position).normalized();
            break;
            
        case CameraMode::FREE:
            // Free camera is controlled by user input
            updateVectors();
            break;
            
        case CameraMode::FIRST_PERSON:
            // First-person view from target
            position = targetPosition + Vector3D(0, 0, 10 * PlanetaryData::AU);
            direction = (targetPosition - position).normalized();
            break;
    }
    
    // Ensure up vector is perpendicular to direction
    Vector3D newRight = direction.cross(up).normalized();
    up = newRight.cross(direction).normalized();
}

void Camera::setMode(CameraMode newMode) {
    mode = newMode;
    update(0); // Update immediately
}

CameraMode Camera::getMode() const {
    return mode;
}

void Camera::setTarget(const Vector3D& newTargetPosition, const Vector3D& newTargetVelocity) {
    targetPosition = newTargetPosition;
    targetVelocity = newTargetVelocity;
}

Matrix4x4 Camera::getViewMatrix() const {
    return Matrix4x4::lookAt(position, position + direction, up);
}

Matrix4x4 Camera::getProjectionMatrix() const {
    return Matrix4x4::perspective(
        fov * M_PI / 180.0, // Convert to radians
        aspectRatio,
        nearPlane,
        farPlane
    );
}

Matrix4x4 Camera::getViewProjectionMatrix() const {
    return getProjectionMatrix() * getViewMatrix();
}

Vector3D Camera::getPosition() const {
    return position;
}

Vector3D Camera::getDirection() const {
    return direction;
}

Vector3D Camera::getUp() const {
    return up;
}

void Camera::setPosition(const Vector3D& newPosition) {
    position = newPosition;
}

void Camera::setDirection(const Vector3D& newDirection) {
    direction = newDirection.normalized();
}

void Camera::setUp(const Vector3D& newUp) {
    up = newUp.normalized();
}

void Camera::setFov(double newFov) {
    fov = std::clamp(newFov, 1.0, 120.0);
}

void Camera::setAspectRatio(double newAspect) {
    aspectRatio = newAspect;
}

void Camera::setClippingPlanes(double near, double far) {
    nearPlane = near;
    farPlane = far;
}

void Camera::moveForward(double amount) {
    position += direction * amount;
}

void Camera::moveBackward(double amount) {
    position -= direction * amount;
}

void Camera::moveLeft(double amount) {
    position -= right * amount;
}

void Camera::moveRight(double amount) {
    position += right * amount;
}

void Camera::moveUp(double amount) {
    position += up * amount;
}

void Camera::moveDown(double amount) {
    position -= up * amount;
}

void Camera::rotateYaw(double angle) {
    yaw += angle;
    updateVectors();
}

void Camera::rotatePitch(double angle) {
    pitch += angle;
    // Clamp pitch to avoid flipping
    pitch = std::clamp(pitch, -89.0, 89.0);
    updateVectors();
}

void Camera::setYaw(double newYaw) {
    yaw = newYaw;
    updateVectors();
}

void Camera::setPitch(double newPitch) {
    pitch = std::clamp(newPitch, -89.0, 89.0);
    updateVectors();
}

double Camera::getYaw() const {
    return yaw;
}

double Camera::getPitch() const {
    return pitch;
}

void Camera::setFollowDistance(double distance) {
    followDistance = distance;
}

void Camera::setTopDownHeight(double height) {
    topDownHeight = height;
}

void Camera::updateVectors() {
    // Calculate new direction based on yaw and pitch
    direction.x = cos(yaw * M_PI / 180.0) * cos(pitch * M_PI / 180.0);
    direction.y = sin(pitch * M_PI / 180.0);
    direction.z = sin(yaw * M_PI / 180.0) * cos(pitch * M_PI / 180.0);
    direction = direction.normalized();
    
    // Recalculate right and up vectors
    right = direction.cross(Vector3D(0, 1, 0)).normalized();
    up = right.cross(direction).normalized();
}

Vector3D Camera::calculateFollowPosition() const {
    // Position camera behind and above the target
    Vector3D offset = direction * (-followDistance);
    offset.y += followHeight;
    return targetPosition + offset;
}

Vector3D Camera::calculateTopDownPosition() const {
    // Find the center of the solar system (approximately the Sun's position)
    // For simplicity, we'll use the target position or origin
    Vector3D center = (targetPosition.magnitude() > 1e6) ? targetPosition : Vector3D::zero();
    
    // Position camera above the center
    return center + Vector3D(0, topDownHeight, 0);
}
