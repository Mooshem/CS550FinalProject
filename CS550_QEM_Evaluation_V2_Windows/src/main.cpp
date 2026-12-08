#include <GLFW/glfw3.h>

#include "mesh.h"
#include "vertex.h"
#include "edge.h"
#include "triangle.h"
#include "camera.h"

#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <fstream>
#include <string>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <cstdint>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

enum DisplayMode
{
	DISPLAY_WIREFRAME,
	DISPLAY_SILHOUETTE,
    DISPLAY_SHADED
};

static GLFWwindow *window;
static Mesh *mesh;
static std::string original_model_path;
static Camera camera;

static glm::vec2 mouse_pos;

static DisplayMode display_mode = DISPLAY_WIREFRAME;
static bool evaluation_view = false;
static glm::mat4 evaluation_model(1.0f);

static void display();
static bool save_mesh_ply(const Mesh &source, const std::string &path);
static bool save_frame_bmp(const std::string &path);
static void run_evaluation();
static std::string model_name();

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

    original_model_path = argv[1];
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

    glm::mat4 model_view = view * (evaluation_view ? evaluation_model : mesh->model);
    glLoadMatrixf(glm::value_ptr(model_view));

    // end TODO

	switch (display_mode)
	{
	default:
		break;
    case DISPLAY_SHADED: {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        const glm::vec3 light = glm::normalize(glm::vec3(0.35f, 0.55f, 1.0f));
        glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(model_view)));
        glBegin(GL_TRIANGLES);
        for (const Triangle *t : mesh->triangles)
        {
            glm::vec3 n = glm::normalize(normal_matrix * t->normal);
            float intensity = glm::clamp(0.25f + 0.75f * std::abs(glm::dot(n, light)), 0.0f, 1.0f);
            glColor3f(0.35f * intensity, 0.58f * intensity, 0.82f * intensity);
            for (const Vertex *v : t->vertices)
                glVertex3fv(glm::value_ptr(v->position));
        }
        glEnd();
        glDisable(GL_DEPTH_TEST);
        break;
    }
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
    case GLFW_KEY_3:
        if (action == GLFW_PRESS) { display_mode = DISPLAY_SHADED; display(); }
        break;
    case GLFW_KEY_O:
        if (action == GLFW_PRESS)
        {
            Mesh *fresh = new Mesh(original_model_path.c_str());
            delete mesh;
            mesh = fresh;
            display();
        }
        break;
    case GLFW_KEY_E:
        if (action == GLFW_PRESS)
            run_evaluation();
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

// Export the actual simplified triangular mesh for independent evaluation.
static bool save_mesh_ply(const Mesh &source, const std::string &path)
{
    std::ofstream out(path.c_str());
    if (!out) return false;
    out.precision(9);
    out << "ply\nformat ascii 1.0\n";
    out << "element vertex " << source.vertices.size() << "\n";
    out << "property float x\nproperty float y\nproperty float z\n";
    out << "element face " << source.triangles.size() << "\n";
    out << "property list uchar int vertex_indices\nend_header\n";
    for (const Vertex *v : source.vertices)
        out << v->position.x << ' ' << v->position.y << ' ' << v->position.z << '\n';
    for (const Triangle *t : source.triangles)
        out << "3 " << t->vertices[0]->index << ' ' << t->vertices[1]->index
            << ' ' << t->vertices[2]->index << '\n';
    return out.good();
}

// Capture the displayed front buffer without adding a PNG dependency.
// 24-bit BMP stores rows bottom-up; OpenGL provides the same orientation.
static bool save_frame_bmp(const std::string &path)
{
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    if (w <= 0 || h <= 0) return false;
    std::vector<unsigned char> rgb(static_cast<size_t>(w) * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_FRONT);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    size_t row_bytes = (static_cast<size_t>(w) * 3 + 3) & ~size_t(3);
    uint32_t image_bytes = static_cast<uint32_t>(row_bytes * h);
    uint32_t file_size = 54 + image_bytes;
    std::ofstream out(path.c_str(), std::ios::binary);
    if (!out) return false;
    unsigned char header[54] = {0};
    header[0] = 'B'; header[1] = 'M';
    auto write32 = [&](int pos, uint32_t value) {
        for (int i = 0; i < 4; ++i) header[pos+i] = (value >> (8*i)) & 255;
    };
    write32(2, file_size); write32(10, 54); write32(14, 40);
    write32(18, static_cast<uint32_t>(w)); write32(22, static_cast<uint32_t>(h));
    header[26] = 1; header[28] = 24; write32(34, image_bytes);
    out.write(reinterpret_cast<const char *>(header), 54);
    std::vector<unsigned char> row(row_bytes, 0);
    for (int y = 0; y < h; ++y)
    {
        for (int x = 0; x < w; ++x)
        {
            size_t i = (static_cast<size_t>(y)*w + x)*3;
            row[x*3+0] = rgb[i+2];
            row[x*3+1] = rgb[i+1];
            row[x*3+2] = rgb[i+0];
        }
        out.write(reinterpret_cast<const char *>(row.data()), row_bytes);
    }
    return out.good();
}

// Re-run each reduction independently from the ORIGINAL mesh. QEM runtime
// excludes PLY loading, writing, image capture, and geometric evaluation.
static std::string model_name()
{
    size_t slash = original_model_path.find_last_of("/\\");
    std::string name = original_model_path.substr(slash == std::string::npos ? 0 : slash + 1);
    size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name = name.substr(0, dot);
    return name.empty() ? "mesh" : name;
}

static void run_evaluation()
{
#ifdef _WIN32
    _mkdir("results");
#else
    mkdir("results", 0755);
#endif
    const int repeats = 5;
    std::ofstream csv("results/" + model_name() + "_qem_runtime.csv");
    std::ofstream raw("results/" + model_name() + "_qem_runtime_repeats.csv");
    if (!csv || !raw) { printf("[EVAL] Cannot open output CSV files\n"); return; }
    csv << "reduction_target_pct,original_faces,target_faces,actual_faces,"
           "actual_vertices,actual_edges,actual_reduction_pct,qem_time_ms,"
           "runtime_std_ms,runtime_min_ms,runtime_max_ms,runtime_repeats\n";
    raw << "reduction_target_pct,repeat,qem_time_ms,actual_faces\n";
    const int reductions[] = {0, 25, 50, 75, 90};
    Mesh *saved_mesh = mesh;
    DisplayMode saved_mode = display_mode;
    evaluation_model = mesh->model;
    evaluation_view = true;
    for (int pct : reductions)
    {
        std::vector<double> timings;
        Mesh *export_mesh = nullptr;
        size_t base_faces = 0, target = 0;
        for (int rep = 0; rep < repeats; ++rep)
        {
            Mesh *trial = new Mesh(original_model_path.c_str());
            base_faces = trial->triangles.size();
            target = pct == 0 ? base_faces :
                std::max<size_t>(4, base_faces * static_cast<size_t>(100 - pct) / 100);
            const auto start = std::chrono::steady_clock::now();
            if (pct != 0) trial->simplify(target);
            const auto finish = std::chrono::steady_clock::now();
            const double ms = pct == 0 ? 0.0 :
                std::chrono::duration<double, std::milli>(finish - start).count();
            timings.push_back(ms);
            raw << pct << ',' << rep + 1 << ',' << ms << ',' << trial->triangles.size() << '\n';
            if (rep == 0) export_mesh = trial;
            else
            {
                if (trial->triangles.size() != export_mesh->triangles.size())
                    printf("[EVAL] WARNING: inconsistent face count for %d%%, repetition %d\n", pct, rep + 1);
                delete trial;
            }
        }
        const double mean = std::accumulate(timings.begin(), timings.end(), 0.0) / timings.size();
        double variance = 0.0;
        for (double t : timings) variance += (t - mean) * (t - mean);
        const double stddev = std::sqrt(variance / std::max<size_t>(1, timings.size() - 1));
        const double actual_pct = base_faces ? 100.0 *
            (1.0 - static_cast<double>(export_mesh->triangles.size()) / base_faces) : 0.0;
        const std::string stem = "results/" + model_name() + "_reduction_" + std::to_string(pct);
        bool ok = save_mesh_ply(*export_mesh, stem + ".ply");
        mesh = export_mesh;
        display_mode = DISPLAY_WIREFRAME;
        display(); ok = save_frame_bmp(stem + "_wireframe.bmp") && ok;
        display_mode = DISPLAY_SILHOUETTE;
        display(); ok = save_frame_bmp(stem + "_silhouette.bmp") && ok;
        display_mode = DISPLAY_SHADED;
        display(); ok = save_frame_bmp(stem + "_shaded.bmp") && ok;
        csv << pct << ',' << base_faces << ',' << target << ','
            << export_mesh->triangles.size() << ',' << export_mesh->vertices.size() << ','
            << export_mesh->edges.size() << ',' << actual_pct << ',' << mean << ','
            << stddev << ',' << *std::min_element(timings.begin(), timings.end()) << ','
            << *std::max_element(timings.begin(), timings.end()) << ',' << repeats << '\n';
        printf("[EVAL] %d%%: %zu -> %zu triangles, %.3f +/- %.3f ms (%d runs), %s\n",
               pct, base_faces, export_mesh->triangles.size(), mean, stddev, repeats,
               ok ? "exported" : "EXPORT FAILED");
        delete export_mesh;
    }
    mesh = saved_mesh;
    display_mode = saved_mode;
    evaluation_view = false;
    display();
    printf("[EVAL] Done: python tools/evaluate_meshes.py --model %s\n", model_name().c_str());
}
