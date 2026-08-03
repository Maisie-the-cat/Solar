#include "matrix4x4.h"
#include <cmath>
#include <cstring>

Matrix4x4::Matrix4x4() {
    *this = identity();
}

Matrix4x4::Matrix4x4(double diagonal) {
    for (int i = 0; i < 16; ++i) {
        data[i] = (i % 5 == 0) ? diagonal : 0.0; // Diagonal elements
    }
}

Matrix4x4 Matrix4x4::identity() {
    Matrix4x4 mat;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            mat(i, j) = (i == j) ? 1.0 : 0.0;
        }
    }
    return mat;
}

Matrix4x4 Matrix4x4::translation(const Vector3D& vec) {
    Matrix4x4 mat = identity();
    mat(0, 3) = vec.x;
    mat(1, 3) = vec.y;
    mat(2, 3) = vec.z;
    return mat;
}

Matrix4x4 Matrix4x4::rotationX(double angle) {
    Matrix4x4 mat = identity();
    double c = cos(angle);
    double s = sin(angle);
    
    mat(1, 1) = c;
    mat(1, 2) = -s;
    mat(2, 1) = s;
    mat(2, 2) = c;
    
    return mat;
}

Matrix4x4 Matrix4x4::rotationY(double angle) {
    Matrix4x4 mat = identity();
    double c = cos(angle);
    double s = sin(angle);
    
    mat(0, 0) = c;
    mat(0, 2) = s;
    mat(2, 0) = -s;
    mat(2, 2) = c;
    
    return mat;
}

Matrix4x4 Matrix4x4::rotationZ(double angle) {
    Matrix4x4 mat = identity();
    double c = cos(angle);
    double s = sin(angle);
    
    mat(0, 0) = c;
    mat(0, 1) = -s;
    mat(1, 0) = s;
    mat(1, 1) = c;
    
    return mat;
}

Matrix4x4 Matrix4x4::scale(const Vector3D& vec) {
    Matrix4x4 mat = identity();
    mat(0, 0) = vec.x;
    mat(1, 1) = vec.y;
    mat(2, 2) = vec.z;
    return mat;
}

Matrix4x4 Matrix4x4::scale(double scalar) {
    return scale(Vector3D(scalar, scalar, scalar));
}

Matrix4x4 Matrix4x4::perspective(double fov, double aspect, double near, double far) {
    Matrix4x4 mat;
    double tanHalfFov = tan(fov / 2.0);
    
    mat(0, 0) = 1.0 / (aspect * tanHalfFov);
    mat(1, 1) = 1.0 / tanHalfFov;
    mat(2, 2) = -(far + near) / (far - near);
    mat(2, 3) = -1.0;
    mat(3, 2) = -(2.0 * far * near) / (far - near);
    mat(3, 3) = 0.0;
    
    return mat;
}

Matrix4x4 Matrix4x4::orthographic(double left, double right, double bottom, double top, double near, double far) {
    Matrix4x4 mat;
    
    mat(0, 0) = 2.0 / (right - left);
    mat(1, 1) = 2.0 / (top - bottom);
    mat(2, 2) = -2.0 / (far - near);
    mat(0, 3) = -(right + left) / (right - left);
    mat(1, 3) = -(top + bottom) / (top - bottom);
    mat(2, 3) = -(far + near) / (far - near);
    mat(3, 3) = 1.0;
    
    return mat;
}

Matrix4x4 Matrix4x4::lookAt(const Vector3D& eye, const Vector3D& center, const Vector3D& up) {
    Vector3D f = (center - eye).normalized();
    Vector3D s = f.cross(up.normalized()).normalized();
    Vector3D u = s.cross(f);
    
    Matrix4x4 mat;
    mat(0, 0) = s.x;
    mat(0, 1) = s.y;
    mat(0, 2) = s.z;
    mat(0, 3) = -s.dot(eye);
    
    mat(1, 0) = u.x;
    mat(1, 1) = u.y;
    mat(1, 2) = u.z;
    mat(1, 3) = -u.dot(eye);
    
    mat(2, 0) = -f.x;
    mat(2, 1) = -f.y;
    mat(2, 2) = -f.z;
    mat(2, 3) = f.dot(eye);
    
    mat(3, 0) = 0.0;
    mat(3, 1) = 0.0;
    mat(3, 2) = 0.0;
    mat(3, 3) = 1.0;
    
    return mat;
}

Matrix4x4 Matrix4x4::operator*(const Matrix4x4& other) const {
    Matrix4x4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            result(i, j) = 0;
            for (int k = 0; k < 4; ++k) {
                result(i, j) += (*this)(i, k) * other(k, j);
            }
        }
    }
    return result;
}

Vector3D Matrix4x4::transform(const Vector3D& vec) const {
    double w = data[3] * vec.x + data[7] * vec.y + data[11] * vec.z + data[15];
    if (w != 0 && w != 1) {
        w = 1.0 / w;
    }
    return Vector3D(
        (data[0] * vec.x + data[4] * vec.y + data[8] * vec.z + data[12]) * w,
        (data[1] * vec.x + data[5] * vec.y + data[9] * vec.z + data[13]) * w,
        (data[2] * vec.x + data[6] * vec.y + data[10] * vec.z + data[14]) * w
    );
}

double& Matrix4x4::operator()(int row, int col) {
    return data[row + col * 4];
}

const double& Matrix4x4::operator()(int row, int col) const {
    return data[row + col * 4];
}

Matrix4x4 Matrix4x4::transpose() const {
    Matrix4x4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            result(i, j) = (*this)(j, i);
        }
    }
    return result;
}

Matrix4x4 Matrix4x4::inverse() const {
    // Simplified inverse for affine transformation matrices
    Matrix4x4 inv = *this;
    
    // Inverse of 3x3 rotation/scale part
    double det = inv(0,0) * (inv(1,1)*inv(2,2) - inv(1,2)*inv(2,1)) -
                 inv(0,1) * (inv(1,0)*inv(2,2) - inv(1,2)*inv(2,0)) +
                 inv(0,2) * (inv(1,0)*inv(2,1) - inv(1,1)*inv(2,0));
    
    if (fabs(det) < 1e-10) {
        return identity(); // Singular matrix
    }
    
    double invDet = 1.0 / det;
    
    Matrix4x4 adj;
    adj(0,0) = (inv(1,1)*inv(2,2) - inv(1,2)*inv(2,1)) * invDet;
    adj(0,1) = (inv(0,2)*inv(2,1) - inv(0,1)*inv(2,2)) * invDet;
    adj(0,2) = (inv(0,1)*inv(1,2) - inv(0,2)*inv(1,1)) * invDet;
    
    adj(1,0) = (inv(1,2)*inv(2,0) - inv(1,0)*inv(2,2)) * invDet;
    adj(1,1) = (inv(0,0)*inv(2,2) - inv(0,2)*inv(2,0)) * invDet;
    adj(1,2) = (inv(0,2)*inv(1,0) - inv(0,0)*inv(1,2)) * invDet;
    
    adj(2,0) = (inv(1,0)*inv(2,1) - inv(1,1)*inv(2,0)) * invDet;
    adj(2,1) = (inv(0,1)*inv(2,0) - inv(0,0)*inv(2,1)) * invDet;
    adj(2,2) = (inv(0,0)*inv(1,1) - inv(0,1)*inv(1,0)) * invDet;
    
    // Inverse of translation part
    Vector3D trans(-inv(0,3), -inv(1,3), -inv(2,3));
    Vector3D newTrans = adj.transform(trans);
    
    Matrix4x4 result;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            result(i, j) = adj(i, j);
        }
        // Access Vector3D components directly
        if (i == 0) result(i, 3) = newTrans.x;
        else if (i == 1) result(i, 3) = newTrans.y;
        else if (i == 2) result(i, 3) = newTrans.z;
    }
    result(3, 3) = 1.0;
    
    return result;
}
