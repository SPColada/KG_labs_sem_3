#ifndef __CAMERA_H__
#define __CAMERA_H__

#include "geometry.h"
#include <cmath>

class Camera {
private:
    Vec3f position_;
    Vec3f target_;
    Vec3f up_;
    Matrix view_;
    Matrix projection_;
    float fov_;
    float aspect_;
    float near_;
    float far_;

public:
    Camera(Vec3f pos, Vec3f tgt, Vec3f up, float fov = 45.0f, float aspect = 1.0f, float n = 0.1f, float f = 100.0f)
        : position_(pos), target_(tgt), up_(up), fov_(fov), aspect_(aspect), near_(n), far_(f) {
        update();
    }

    void update() {
        Vec3f z = (position_ - target_).normalize();
        Vec3f x = cross(up_, z).normalize();
        Vec3f y = cross(z, x).normalize();

        view_ = Matrix::identity();
        for (int i = 0; i < 3; i++) {
            view_[0][i] = x[i];
            view_[1][i] = y[i];
            view_[2][i] = z[i];
            view_[i][3] = -(x[i] * position_.x + y[i] * position_.y + z[i] * position_.z);
        }

        float tan_half_fov = tanf(fov_ * M_PI / 360.0f);
        projection_ = Matrix::identity();
        projection_[0][0] = 1.0f / (aspect_ * tan_half_fov);
        projection_[1][1] = 1.0f / tan_half_fov;
        projection_[2][2] = -(far_ + near_) / (far_ - near_);
        projection_[2][3] = -(2.0f * far_ * near_) / (far_ - near_);
        projection_[3][2] = -1.0f;
        projection_[3][3] = 0.0f;
    }

    Matrix get_view() const { return view_; }
    Matrix get_projection() const { return projection_; }
    Matrix get_view_projection() const { return projection_ * view_; }

    Vec3f get_position() const { return position_; }
    Vec3f get_target() const { return target_; }
    Vec3f get_up() const { return up_; }

    void set_position(Vec3f pos) { position_ = pos; update(); }
    void set_target(Vec3f tgt) { target_ = tgt; update(); }
    void set_up(Vec3f up) { up_ = up; update(); }
    void set_fov(float fov) { fov_ = fov; update(); }
    void set_aspect(float aspect) { aspect_ = aspect; update(); }
    void set_clip(float n, float f) { near_ = n; far_ = f; update(); }

    void move_forward(float d) {
        Vec3f direction = (target_ - position_).normalize();
        position_ = position_ + direction * d;
        target_ = target_ + direction * d;
        update();
    }

    void move_right(float d) {
        Vec3f direction = cross((target_ - position_).normalize(), up_).normalize();
        position_ = position_ + direction * d;
        target_ = target_ + direction * d;
        update();
    }

    void move_up(float d) {
        position_ = position_ + up_ * d;
        target_ = target_ + up_ * d;
        update();
    }
};

#endif