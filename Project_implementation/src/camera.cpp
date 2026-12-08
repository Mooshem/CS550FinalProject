#include <cmath>
#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "camera.h"

#include <glm/ext/quaternion_trigonometric.hpp>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/norm.hpp>

const glm::vec3 &Camera::target() const
{
	return _target;
}

void Camera::set_target(const glm::vec3 &target)
{
	_target = target;
	_dirty_mask |= DIRTY_VIEW;
}

float Camera::target_distance() const
{
	return _target_distance;
}

void Camera::set_target_distance(float target_distance)
{
	_target_distance = target_distance;
	_dirty_mask |= DIRTY_VIEW;
}

const glm::quat &Camera::orientation() const
{
	return _orientation;
}

void Camera::set_orientation(const glm::quat &q)
{
	_orientation = q;
	_dirty_mask |= DIRTY_VIEW;
}

void Camera::set_size(int width, int height)
{
	_width = width;
	_height = height;
	_dirty_mask |= DIRTY_PROJECTION;
}

int Camera::width() const
{
	return _width;
}

int Camera::height() const
{
	return _height;
}

void Camera::validate()
{
	if (_dirty_mask & DIRTY_PROJECTION)
	{
		// Compute projection matrix

		float aspect = static_cast<float>(_width) / static_cast<float>(_height);
		if (aspect > 1.0f)
			_projection = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -10.0f, 10.0f);
		else
		{
			float inv_aspect = 1.0f / aspect;
			_projection = glm::ortho(-1.0f, 1.0f, -inv_aspect, inv_aspect, -10.0f, 10.0f);
		}
	}

	if (_dirty_mask & DIRTY_VIEW)
	{
		// Compute view matrix and vectors

		_front = glm::normalize(_orientation * glm::vec3(0.0f, 0.0f, -1.0f));
		_right = glm::normalize(_orientation * glm::vec3(1.0f, 0.0f, 0.0f));
		_up = glm::normalize(_orientation * glm::vec3(0.0f, 1.0f, 0.0f));

		_position = _target - _target_distance * _front;
		_view = glm::lookAt(_position, _target, _up);
	}

	_dirty_mask = 0;
}

const glm::mat4 &Camera::projection()
{
	validate();
	return _projection;
}

const glm::mat4 &Camera::view()
{
	validate();
	return _view;
}

const glm::vec3 &Camera::position()
{
	validate();
	return _position;
}

const glm::vec3 &Camera::front()
{
	validate();
	return _front;
}

const glm::vec3 &Camera::right()
{
	validate();
	return _right;
}

const glm::vec3 &Camera::up()
{
	validate();
	return _up;
}


static glm::vec3 project_to_sphere(
    const glm::vec2 &pos,
    const glm::vec2 &dim
)
{
    // Convert pixel coordinates to normalized device coordinates.
    // The origin is at the center, with positive Y pointing upward.
    float x = (2.0f * pos.x - dim.x) / dim.x;
    float y = (dim.y - 2.0f * pos.y) / dim.y;

    float r2 = x * x + y * y;

    // Project points inside the unit circle onto the sphere.
    if (r2 <= 1.0f)
    {
        return glm::vec3(x, y, std::sqrt(1.0f - r2));
    }

    // Points outside the sphere are clamped to its equator.
    float inv_length = 1.0f / std::sqrt(r2);
    return glm::vec3(x * inv_length, y * inv_length, 0.0f);
}


void Camera::trackball(const glm::vec2 &old_pos, const glm::vec2 &new_pos)
{
    glm::vec2 dim(
        static_cast<float>(_width),
        static_cast<float>(_height)
    );

    glm::vec3 p0 = project_to_sphere(old_pos, dim);
    glm::vec3 p1 = project_to_sphere(new_pos, dim);

    // Find the rotation taking p0 to p1.
    float cos_angle = glm::clamp(glm::dot(p0, p1), -1.0f, 1.0f);
    glm::vec3 axis = glm::cross(p0, p1);
    float sin_angle = glm::length(axis);

    if (sin_angle > 1e-6f)
    {
        float angle = std::atan2(sin_angle, cos_angle);
        axis /= sin_angle;

        glm::quat delta = glm::angleAxis(angle, axis);

        // The mouse-derived rotation is expressed in camera-local space.
        _orientation = glm::normalize(_orientation * delta);
    }
    else if (cos_angle < 0.0f)
    {
        // Handle the rare case where the vectors point in opposite directions.
        glm::vec3 axis = glm::cross(p0, glm::vec3(1.0f, 0.0f, 0.0f));

        if (glm::length(axis) < 1e-6f)
            axis = glm::cross(p0, glm::vec3(0.0f, 1.0f, 0.0f));

        axis = glm::normalize(axis);

        glm::quat delta = glm::angleAxis(glm::pi<float>(), axis);
        _orientation = glm::normalize(_orientation * delta);
    }

    _dirty_mask |= DIRTY_VIEW;
}

void Camera::reset()
{
	_target = glm::vec3(0.0f);
	_target_distance = 1.0f;
	_orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

	_dirty_mask = DIRTY_VIEW | DIRTY_PROJECTION;
}

Camera::Camera() :
	_dirty_mask(-1),
	_target(0.0f),
	_target_distance(1.0f),
	_orientation(1.0f, 0.0f, 0.0f, 0.0f),
	_width(1), _height(1),
	_projection(0.0f),
	_view(0.0f),
	_position(0.0f),
	_front(0.0f), _right(0.0f), _up(0.0f)
{

}
