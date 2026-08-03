#pragma once

#include <cmath>
#include <iostream>

class Vector3D {
public:
    double x, y, z;
    
    // Constructors
    Vector3D() : x(0), y(0), z(0) {}
    Vector3D(double x, double y, double z) : x(x), y(y), z(z) {}
    
    // Basic operations
    Vector3D operator+(const Vector3D& other) const {
        return Vector3D(x + other.x, y + other.y, z + other.z);
    }
    
    Vector3D operator-(const Vector3D& other) const {
        return Vector3D(x - other.x, y - other.y, z - other.z);
    }
    
    Vector3D operator*(double scalar) const {
        return Vector3D(x * scalar, y * scalar, z * scalar);
    }
    
    Vector3D operator/(double scalar) const {
        return Vector3D(x / scalar, y / scalar, z / scalar);
    }
    
    // Dot product
    double dot(const Vector3D& other) const {
        return x * other.x + y * other.y + z * other.z;
    }
    
    // Cross product
    Vector3D cross(const Vector3D& other) const {
        return Vector3D(
            y * other.z - z * other.y,
            z * other.x - x * other.z,
            x * other.y - y * other.x
        );
    }
    
    // Magnitude
    double magnitude() const {
        return sqrt(x * x + y * y + z * z);
    }
    
    // Squared magnitude
    double magnitudeSquared() const {
        return x * x + y * y + z * z;
    }
    
    // Normalize
    Vector3D normalized() const {
        double mag = magnitude();
        if (mag > 0) {
            return *this / mag;
        }
        return *this;
    }
    
    // Distance to another vector
    double distanceTo(const Vector3D& other) const {
        return (*this - other).magnitude();
    }
    
    // Compound assignment operators
    Vector3D& operator+=(const Vector3D& other) {
        x += other.x; y += other.y; z += other.z;
        return *this;
    }
    
    Vector3D& operator-=(const Vector3D& other) {
        x -= other.x; y -= other.y; z -= other.z;
        return *this;
    }
    
    Vector3D& operator*=(double scalar) {
        x *= scalar; y *= scalar; z *= scalar;
        return *this;
    }
    
    Vector3D& operator/=(double scalar) {
        x /= scalar; y /= scalar; z /= scalar;
        return *this;
    }
    
    // Equality
    bool operator==(const Vector3D& other) const {
        return x == other.x && y == other.y && z == other.z;
    }
    
    bool operator!=(const Vector3D& other) const {
        return !(*this == other);
    }
    
    // Output
    friend std::ostream& operator<<(std::ostream& os, const Vector3D& vec) {
        os << "(" << vec.x << ", " << vec.y << ", " << vec.z << ")";
        return os;
    }
    
    // Static methods
    static Vector3D zero() { return Vector3D(0, 0, 0); }
    static Vector3D one() { return Vector3D(1, 1, 1); }
    static Vector3D unitX() { return Vector3D(1, 0, 0); }
    static Vector3D unitY() { return Vector3D(0, 1, 0); }
    static Vector3D unitZ() { return Vector3D(0, 0, 1); }
};

// Vector operations
inline Vector3D operator*(double scalar, const Vector3D& vec) {
    return vec * scalar;
}

inline double distance(const Vector3D& a, const Vector3D& b) {
    return a.distanceTo(b);
}
