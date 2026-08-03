#pragma once

#include "vector3d.h"

class Matrix4x4 {
public:
    double data[16]; // Column-major order
    
    // Constructors
    Matrix4x4();
    Matrix4x4(double diagonal);
    
    // Identity matrix
    static Matrix4x4 identity();
    
    // Translation matrix
    static Matrix4x4 translation(const Vector3D& vec);
    
    // Rotation matrices
    static Matrix4x4 rotationX(double angle);
    static Matrix4x4 rotationY(double angle);
    static Matrix4x4 rotationZ(double angle);
    
    // Scaling matrix
    static Matrix4x4 scale(const Vector3D& vec);
    static Matrix4x4 scale(double scalar);
    
    // Perspective projection
    static Matrix4x4 perspective(double fov, double aspect, double near, double far);
    
    // Orthographic projection
    static Matrix4x4 orthographic(double left, double right, double bottom, double top, double near, double far);
    
    // LookAt matrix (view matrix)
    static Matrix4x4 lookAt(const Vector3D& eye, const Vector3D& center, const Vector3D& up);
    
    // Matrix multiplication
    Matrix4x4 operator*(const Matrix4x4& other) const;
    
    // Vector transformation
    Vector3D transform(const Vector3D& vec) const;
    
    // Access elements
    double& operator()(int row, int col);
    const double& operator()(int row, int col) const;
    
    // Transpose
    Matrix4x4 transpose() const;
    
    // Inverse
    Matrix4x4 inverse() const;
};
