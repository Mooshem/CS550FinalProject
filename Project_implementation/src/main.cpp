#include <GLFW/glfw3.h>

#include "mesh.h"
#include "vertex.h"
#include "edge.h"
#include "triangle.h"
#include "camera.h"

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>

enum DisplayMode
{
	DISPLAY_WIREFRAME,
	DISPLAY_SILHOUETTE
};

static GLFWwindow *window;
static Mesh *mesh;
static Camera camera;

static glm::vec2 mouse_pos;

static DisplayMode display_mode = DISPLAY_WIREFRAME;

static void display();

static void on_resize(GLFWwindow *window, int width, int height);
static void on_key(GLFWwindow *window, int key, int scancode, int action, int mods);
static void on_mouse_motion(GLFWwindow *window, double xpos, double ypos);

int main(int argc, char *argv[])
{
	if (argc < 2)
	{
		printf("Usage: learnply2 <path>\n");
		return 1;
	}

	if (!glfwInit())
	{
		printf("glfwInit failed\n");
		return 1;
	}

	window = glfwCreateWindow(640, 480, "learnply2", nullptr, nullptr);
	if (!window)
	{
		glfwTerminate();
		printf("glfwCreateWindow failed\n");
		return 1;
	}

	glfwMakeContextCurrent(window);
	glfwSwapInterval(1);

	glfwSetWindowSizeCallback(window, on_resize);
	glfwSetKeyCallback(window, on_key);
	glfwSetCursorPosCallback(window, on_mouse_motion);

	mesh = new Mesh(argv[1]);

	camera.reset();

	int width, height;
	glfwGetFramebufferSize(window, &width, &height);
	camera.set_size(width, height);

	glfwShowWindow(window);
	display();
	while (!glfwWindowShouldClose(window))
		glfwWaitEvents();

	delete mesh;
	glfwTerminate();
	return 0;
}

static void display()
{
	glViewport(0, 0, camera.width(), camera.height());

	glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	const glm::mat4 &projection = camera.projection();
	glMatrixMode(GL_PROJECTION);
	glLoadMatrixf(glm::value_ptr(projection));

	// TODO: modify the below lines to apply the mesh's model matrix to center and scale the
	// mesh to be in view
    
    const glm::mat4 &view = camera.view();
    glMatrixMode(GL_MODELVIEW);

    glm::mat4 model_view = view * mesh->model;
    glLoadMatrixf(glm::value_ptr(model_view));

    // end TODO

	switch (display_mode)
	{
	default:
		break;
	case DISPLAY_WIREFRAME: {
		glLineWidth(1.0f);

		glColor3f(0.0f, 0.0f, 0.0f);

		glBegin(GL_LINES);
		for (size_t i = 0; i < mesh->edges.size(); ++i)
		{
			Edge *e = mesh->edges[i];
			glVertex3fv(glm::value_ptr(e->vertices[0]->position));
			glVertex3fv(glm::value_ptr(e->vertices[1]->position));
		}
		glEnd();

		break;
	}
	
    
    case DISPLAY_SILHOUETTE: {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);

        // Draw the model as a solid white surface.
        glColor3f(1.0f, 1.0f, 1.0f);
        glBegin(GL_TRIANGLES);

        for (Triangle *t : mesh->triangles)
        {
            for (Vertex *v : t->vertices)
                glVertex3fv(glm::value_ptr(v->position));
        }

        glEnd();

        // Convert triangle normals into view space.
        glm::mat3 normal_matrix =
            glm::transpose(glm::inverse(glm::mat3(model_view)));

        // Draw edges separating front-facing and back-facing triangles.
        glLineWidth(2.0f);
        glColor3f(0.0f, 0.0f, 0.0f);

        // Offset lines slightly toward the camera to avoid z-fighting.
        glEnable(GL_POLYGON_OFFSET_LINE);
        glPolygonOffset(-1.0f, -1.0f);

        glBegin(GL_LINES);

        for (Edge *e : mesh->edges)
        {
            Triangle *t0 = e->triangles[0];
            Triangle *t1 = e->triangles[1];

            // A boundary edge belongs to only one triangle.
            if (t0 == nullptr || t1 == nullptr)
            {
                glVertex3fv(glm::value_ptr(e->vertices[0]->position));
                glVertex3fv(glm::value_ptr(e->vertices[1]->position));
                continue;
            }

            glm::vec3 n0 =
                glm::normalize(normal_matrix * t0->normal);
            glm::vec3 n1 =
                glm::normalize(normal_matrix * t1->normal);

            // With the camera looking down its -Z axis, a negative
            // dot product indicates a front-facing normal.
            bool front0 = glm::dot(n0, camera.front()) < 0.0f;
            bool front1 = glm::dot(n1, camera.front()) < 0.0f;

            if (front0 != front1)
            {
                glVertex3fv(glm::value_ptr(e->vertices[0]->position));
                glVertex3fv(glm::value_ptr(e->vertices[1]->position));
            }
        }

        glEnd();

        glDisable(GL_POLYGON_OFFSET_LINE);
        glDisable(GL_DEPTH_TEST);
        break;
    }
    }

	glfwSwapBuffers(window);
}

static void on_resize(GLFWwindow *window, int width, int height)
{
	camera.set_size(width, height);
	display();
}

static void on_key(GLFWwindow *window, int key, int scancode, int action, int mods)
{
	switch (key)
	{
	default:
		break;
	case GLFW_KEY_ESCAPE:
		if (action == GLFW_PRESS)
			glfwSetWindowShouldClose(window, 1);
		break;
	case GLFW_KEY_R:
		if (action == GLFW_PRESS)
		{
			camera.reset();
			display();
		}
		break;
	case GLFW_KEY_1:
		if (action == GLFW_PRESS)
		{
			display_mode = DISPLAY_WIREFRAME;
			display();
		}
		break;
	case GLFW_KEY_2:
		if (action == GLFW_PRESS)
		{
			display_mode = DISPLAY_SILHOUETTE;
			display();
		}
		break;
	case GLFW_KEY_S:
		if (action == GLFW_PRESS)
		{
			// Each press removes roughly ten percent of the remaining faces.
			// The simplifier changes mesh geometry, not the camera or model scale.
			if (mesh->triangles.size() > 4)
			{
				size_t target = static_cast<size_t>(mesh->triangles.size() * 0.90);
				mesh->simplify(target < 4 ? 4 : target);
				display();
			}
		}
		break;
	}
}

static void on_mouse_motion(GLFWwindow *window, double xpos, double ypos)
{
	const glm::vec2 new_pos(static_cast<float>(xpos), static_cast<float>(ypos));
	const glm::vec2 old_pos = mouse_pos;
	mouse_pos = new_pos;

	if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_1) == GLFW_PRESS)
	{
		camera.trackball(old_pos, new_pos);
		display();
	}
}
