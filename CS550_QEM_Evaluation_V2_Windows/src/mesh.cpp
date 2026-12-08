#include "mesh.h"

#include "vertex.h"
#include "edge.h"
#include "triangle.h"

#include "ply.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>
#include <queue>
#include <unordered_set>
#include <vector>
#include <cmath>
#include <limits>

typedef struct {
	float x, y, z;
	void *other_properties;
} PlyVertex;

typedef struct {
	unsigned char nverts;
	int *vertices;
	void *other_properties;
} PlyFace;

static bool read_ply_file(const char *file_name, std::vector<Vertex *> *vertices, std::vector<Triangle *> *triangles)
{
	int element_count;
	char *element_name;
	FILE *in_file;

	// Read in the original PLY object
	in_file = fopen(file_name, "r");
	if (in_file == NULL)
	{
		printf("[read_ply_file] Cannot open file `%s'", file_name);
		return false;
	}

	PlyFile *in_ply = read_ply(in_file);
	if (!in_ply)
	{
		fclose(in_file);
		printf("[read_ply_file] Failed to read file `%s'", file_name);
		return false;
	}

	PlyProperty vertex_properties[] = { // list of property information for a vertex 
		{const_cast<char *>("x"), Float32, Float32, offsetof(PlyVertex,x), 0, 0, 0, 0},
		{const_cast<char *>("y"), Float32, Float32, offsetof(PlyVertex,y), 0, 0, 0, 0},
		{const_cast<char *>("z"), Float32, Float32, offsetof(PlyVertex,z), 0, 0, 0, 0},
	};

	PlyProperty face_properties[] = { // list of property information for a face 
		{const_cast<char *>("vertex_indices"), Int32, Int32, offsetof(PlyFace,vertices), 1, Uint8, Uint8, offsetof(PlyFace,nverts)}
	};

	for (int i = 0; i < in_ply->num_elem_types; i++)
	{
		// prepare to read the i'th list of elements 
		element_name = setup_element_read_ply(in_ply, i, &element_count);

		if (equal_strings("vertex", element_name)) {

			// set up for getting vertex elements 
			setup_property_ply(in_ply, &vertex_properties[0]);
			setup_property_ply(in_ply, &vertex_properties[1]);
			setup_property_ply(in_ply, &vertex_properties[2]);
			get_other_properties_ply(in_ply, offsetof(PlyVertex, other_properties));

			// grab all the vertex elements 
			PlyVertex *ply_vert = new PlyVertex;
			for (int j = 0; j < element_count; j++)
			{
				get_element_ply(in_ply, ply_vert);
				Vertex *new_vert = new Vertex;
				new_vert->position = glm::vec3(ply_vert->x, ply_vert->y, ply_vert->z);
				new_vert->index = vertices->size();
				vertices->push_back(new_vert);
			}
			delete ply_vert;
		}

		else if (equal_strings("face", element_name)) {

			// set up for getting face elements
			setup_property_ply(in_ply, &face_properties[0]);
			get_other_properties_ply(in_ply, offsetof(PlyFace, other_properties));

			// grab all the face elements 
			PlyFace *ply_face = new PlyFace;
			for (int j = 0; j < element_count; j++)
			{
				get_element_ply(in_ply, ply_face);
				Triangle *t = new Triangle;
				t->vertices[0] = reinterpret_cast<Vertex *>(ply_face->vertices[0]);
				t->vertices[1] = reinterpret_cast<Vertex *>(ply_face->vertices[1]);
				t->vertices[2] = reinterpret_cast<Vertex *>(ply_face->vertices[2]);

				t->index = triangles->size();
				triangles->push_back(t);
			}
			delete ply_face;
		}
		else
			get_other_element_ply(in_ply);
	}

	free_ply(in_ply);
	fclose(in_file);

	// fix indices
	for (size_t i = 0; i < triangles->size(); ++i)
	{
		Triangle *t = (*triangles)[i];
		for (size_t j = 0; j < 3; ++j)
		{
			size_t index = reinterpret_cast<size_t>(t->vertices[j]);
			if (index >= vertices->size())
			{
				printf("[read_ply_file] triangle vertex index out of bounds\n");
				goto failure;
			}
			Vertex *v = t->vertices[j] = (*vertices)[index];
			v->triangles.push_back(t);
		}
	}

	return true;

failure:
	for (Vertex *v : *vertices)
		delete v;
	vertices->clear();

	for (Triangle *t : *triangles)
		delete t;
	triangles->clear();

	return false;
}

static Edge *find_edge(const Vertex *v0, const Vertex *v1)
{
	for (Edge *e : v0->edges)
	{
		if (e->vertices[0] == v1 || e->vertices[1] == v1)
			return e;
	}

	return nullptr;
}

static bool build_edges(const std::vector<Triangle *> &triangles, std::vector<Edge *> *edges)
{
	for (Triangle *t : triangles)
	{
		for (size_t i = 0; i < 3; ++i)
		{
			Vertex *v0 = t->vertices[i];
			Vertex *v1 = t->vertices[(i + 1) % 3];

			Edge *e = find_edge(v0, v1);
			if (e == nullptr)
			{
				e = new Edge;
				e->vertices[0] = v0;
				e->vertices[1] = v1;
				e->index = edges->size();
				edges->push_back(e);

				v0->edges.push_back(e);
				v1->edges.push_back(e);
			}

			if (e->triangles[0] == nullptr)
				e->triangles[0] = t;
			else if (e->triangles[1] == nullptr)
				e->triangles[1] = t;
			else
			{
				printf("[build_edges] non-manifold input\n");
				goto failure;
			}

			t->edges[i] = e;
		}
	}

	return true;

failure:
	for (Edge *e : (*edges))
		delete e;
	edges->clear();
	return false;
}


namespace
{
    // A QEM is stored as a full matrix for clarity. It is symmetric, so only
    // ten values are mathematically independent (as described in the paper).
    struct Contraction
    {
        double cost;
        int keep;
        int remove;
        unsigned keep_version;
        unsigned remove_version;
        glm::dvec3 position;

        bool operator<(const Contraction &other) const
        {
            // priority_queue is a max heap; reverse the comparison.
            return cost > other.cost;
        }
    };

    static double evaluate_quadric(const glm::dmat4 &q, const glm::dvec3 &p)
    {
        glm::dvec4 h(p, 1.0);
        return glm::dot(h, q * h);
    }

    static bool find_optimal_position(
        const glm::dmat4 &q,
        const glm::dvec3 &a,
        const glm::dvec3 &b,
        glm::dvec3 &best,
        double &cost)
    {
        // The upper-left 3x3 system is the derivative of v'Qv = 0.
        glm::dmat3 matrix(q);
        glm::dvec3 rhs(-q[3][0], -q[3][1], -q[3][2]);

        bool solved = false;
        double determinant = glm::determinant(matrix);
        if (std::abs(determinant) > 1e-12)
        {
            best = glm::inverse(matrix) * rhs;
            solved = std::isfinite(best.x) && std::isfinite(best.y) &&
                     std::isfinite(best.z);
        }

        // Degenerate quadrics are common around planar regions. First try
        // the minimum on the segment, then the two endpoints and midpoint.
        if (!solved)
        {
            glm::dvec3 direction = b - a;
            glm::dvec4 ah(a, 1.0), dh(direction, 0.0);
            double denominator = glm::dot(dh, q * dh);
            double t = 0.5;
            if (std::abs(denominator) > 1e-12)
                t = glm::clamp(-glm::dot(dh, q * ah) / denominator, 0.0, 1.0);

            glm::dvec3 candidates[4] = {
                a, b, (a + b) * 0.5, a + t * direction
            };
            best = candidates[0];
            cost = evaluate_quadric(q, best);
            for (int i = 1; i < 4; ++i)
            {
                double candidate_cost = evaluate_quadric(q, candidates[i]);
                if (candidate_cost < cost)
                {
                    cost = candidate_cost;
                    best = candidates[i];
                }
            }
            return true;
        }

        cost = evaluate_quadric(q, best);
        if (!std::isfinite(cost))
            return false;
        if (cost < 0.0 && cost > -1e-8)
            cost = 0.0;
        return true;
    }
}

void Mesh::simplify(size_t target_face_count)
{
    if (triangles.size() <= target_face_count || vertices.size() < 4)
        return;

    const size_t original_face_count = triangles.size();
    const int vertex_count = static_cast<int>(vertices.size());
    std::vector<glm::dvec3> positions(vertex_count);
    for (int i = 0; i < vertex_count; ++i)
        positions[i] = glm::dvec3(vertices[i]->position);
    std::vector<glm::dmat4> quadrics(vertex_count, glm::dmat4(0.0));
    std::vector<bool> vertex_alive(vertex_count, true);
    std::vector<unsigned> versions(vertex_count, 0);

    struct Face
    {
        int v[3];
        bool alive = true;
    };

    std::vector<Face> faces;
    faces.reserve(triangles.size());
    for (Triangle *triangle : triangles)
    {
        Face face;
        for (int k = 0; k < 3; ++k)
            face.v[k] = static_cast<int>(triangle->vertices[k]->index);
        faces.push_back(face);
    }

    // Build the initial plane quadrics: each triangle contributes pp^T
    // to each of its three vertices. Plane normals are unit length.
    for (size_t i = 0; i < faces.size(); ++i)
    {
        const Face &f = faces[i];
        glm::dvec3 a = positions[f.v[0]];
        glm::dvec3 b = positions[f.v[1]];
        glm::dvec3 c = positions[f.v[2]];
        glm::dvec3 n = glm::cross(b - a, c - a);
        double length = glm::length(n);
        if (length < 1e-15)
            continue;
        n /= length;
        double d = -glm::dot(n, a);
        glm::dvec4 plane(n, d);
        glm::dmat4 fundamental(0.0);
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column)
                fundamental[column][row] = plane[row] * plane[column];
        for (int k = 0; k < 3; ++k)
            quadrics[f.v[k]] += fundamental;
    }

    // Preserve open boundaries with weighted constraint planes. This follows
    // the paper's boundary treatment: a plane perpendicular to the face and
    // passing through each boundary edge is added to both edge endpoints.
    const double boundary_weight = 1000.0;
    for (Edge *edge : edges)
    {
        if (edge->triangles[0] == nullptr || edge->triangles[1] != nullptr)
            continue;

        int a_index = static_cast<int>(edge->vertices[0]->index);
        int b_index = static_cast<int>(edge->vertices[1]->index);
        glm::dvec3 a = positions[a_index];
        glm::dvec3 b = positions[b_index];
        glm::dvec3 edge_direction = b - a;
        glm::dvec3 face_normal(edge->triangles[0]->normal);
        glm::dvec3 normal = glm::cross(edge_direction, face_normal);
        double length = glm::length(normal);
        if (length < 1e-15)
            continue;

        normal /= length;
        double d = -glm::dot(normal, a);
        glm::dvec4 plane(normal, d);
        glm::dmat4 constraint(0.0);
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column)
                constraint[column][row] =
                    boundary_weight * plane[row] * plane[column];

        quadrics[a_index] += constraint;
        quadrics[b_index] += constraint;
    }

    std::vector<std::unordered_set<int> > incident_faces(vertex_count);
    std::vector<std::unordered_set<int> > neighbors(vertex_count);

    auto add_face = [&](int face_index)
    {
        Face &f = faces[face_index];
        if (!f.alive) return;
        for (int k = 0; k < 3; ++k)
        {
            int v = f.v[k];
            incident_faces[v].insert(face_index);
            neighbors[v].insert(f.v[(k + 1) % 3]);
            neighbors[v].insert(f.v[(k + 2) % 3]);
        }
    };

    for (size_t i = 0; i < faces.size(); ++i)
        add_face(static_cast<int>(i));

    std::priority_queue<Contraction> candidates;

    auto push_candidate = [&](int a, int b)
    {
        if (a == b || !vertex_alive[a] || !vertex_alive[b])
            return;
        if (a > b) std::swap(a, b);
        if (neighbors[a].find(b) == neighbors[a].end())
            return;

        glm::dmat4 combined = quadrics[a] + quadrics[b];
        glm::dvec3 target;
        double cost = 0.0;
        if (!find_optimal_position(combined, positions[a], positions[b], target, cost))
            return;

        candidates.push({cost, a, b, versions[a], versions[b], target});
    };

    for (int v = 0; v < vertex_count; ++v)
        for (int n : neighbors[v])
            if (v < n) push_candidate(v, n);

    size_t live_faces = faces.size();

    while (live_faces > target_face_count && !candidates.empty())
    {
        Contraction candidate = candidates.top();
        candidates.pop();

        int keep = candidate.keep;
        int remove = candidate.remove;

        // Discard heap entries invalidated by an earlier contraction.
        if (!vertex_alive[keep] || !vertex_alive[remove] ||
            candidate.keep_version != versions[keep] ||
            candidate.remove_version != versions[remove] ||
            neighbors[keep].find(remove) == neighbors[keep].end())
            continue;

        // Manifold link condition: an edge can collapse only when the common
        // one-ring neighbors are exactly its opposing face vertices. This
        // prevents duplicate faces and most non-manifold contractions.
        std::unordered_set<int> opposite;
        for (int face_index : incident_faces[keep])
        {
            const Face &f = faces[face_index];
            if (!f.alive) continue;
            bool has_remove = false;
            for (int k = 0; k < 3; ++k)
                if (f.v[k] == remove) has_remove = true;
            if (!has_remove) continue;
            for (int k = 0; k < 3; ++k)
                if (f.v[k] != keep && f.v[k] != remove)
                    opposite.insert(f.v[k]);
        }
        if (opposite.empty() || opposite.size() > 2)
            continue;
        size_t common_count = 0;
        bool invalid_link = false;
        for (int n : neighbors[keep])
            if (neighbors[remove].count(n))
            {
                ++common_count;
                if (!opposite.count(n)) invalid_link = true;
            }
        if (invalid_link || common_count != opposite.size())
            continue;

        // Do not collapse an interior edge connecting two boundary vertices.
        // Such a contraction can pinch separate boundary loops together.
        auto is_boundary_vertex = [&](int vertex)
        {
            for (int neighbor : neighbors[vertex])
            {
                int edge_face_count = 0;
                for (int fi : incident_faces[vertex])
                {
                    const Face &f = faces[fi];
                    if (!f.alive) continue;
                    for (int k = 0; k < 3; ++k)
                        if (f.v[k] == neighbor) { ++edge_face_count; break; }
                }
                if (edge_face_count == 1) return true;
            }
            return false;
        };
        if (opposite.size() == 2 && is_boundary_vertex(keep) &&
            is_boundary_vertex(remove))
            continue;

        // Do not allow a contraction that flips any surviving adjacent face.
        bool would_flip = false;
        std::unordered_set<int> affected = incident_faces[keep];
        affected.insert(incident_faces[remove].begin(), incident_faces[remove].end());
        for (int face_index : affected)
        {
            const Face &f = faces[face_index];
            if (!f.alive) continue;

            int old_v[3] = {f.v[0], f.v[1], f.v[2]};
            glm::dvec3 old_a = positions[old_v[0]];
            glm::dvec3 old_b = positions[old_v[1]];
            glm::dvec3 old_c = positions[old_v[2]];
            glm::dvec3 old_normal = glm::cross(old_b - old_a, old_c - old_a);

            int new_v[3];
            for (int k = 0; k < 3; ++k)
                new_v[k] = (f.v[k] == remove) ? keep : f.v[k];

            if (new_v[0] == new_v[1] || new_v[1] == new_v[2] || new_v[2] == new_v[0])
                continue;

            glm::dvec3 p[3];
            for (int k = 0; k < 3; ++k)
                p[k] = (new_v[k] == keep) ? candidate.position : positions[new_v[k]];

            glm::dvec3 new_normal = glm::cross(p[1] - p[0], p[2] - p[0]);
            if (glm::length(new_normal) < 1e-14 ||
                glm::dot(old_normal, new_normal) <= 0.0)
            {
                would_flip = true;
                break;
            }
        }
        if (would_flip)
            continue;

        // Remove old local connectivity before changing face indices.
        std::unordered_set<int> touched_neighbors = neighbors[keep];
        touched_neighbors.insert(neighbors[remove].begin(), neighbors[remove].end());
        for (int face_index : affected)
        {
            Face &f = faces[face_index];
            if (!f.alive) continue;
            for (int k = 0; k < 3; ++k)
            {
                int v = f.v[k];
                incident_faces[v].erase(face_index);
            }
        }

        // Contract remove into keep and merge their accumulated error.
        positions[keep] = candidate.position;
        quadrics[keep] += quadrics[remove];
        vertex_alive[remove] = false;
        ++versions[keep];
        ++versions[remove];

        for (int face_index : affected)
        {
            Face &f = faces[face_index];
            if (!f.alive) continue;

            for (int k = 0; k < 3; ++k)
                if (f.v[k] == remove) f.v[k] = keep;

            if (f.v[0] == f.v[1] || f.v[1] == f.v[2] || f.v[2] == f.v[0])
            {
                f.alive = false;
                --live_faces;
            }
            else
            {
                add_face(face_index);
            }
        }

        // Reconstruct adjacency for every vertex touched by this collapse.
        // Never remove a neighbor merely because one incident face changed:
        // multiple faces can support the same edge.
        touched_neighbors.insert(keep);
        touched_neighbors.insert(remove);
        for (int v : touched_neighbors)
        {
            if (!vertex_alive[v]) { neighbors[v].clear(); continue; }
            neighbors[v].clear();
            for (int fi : incident_faces[v])
            {
                const Face &f = faces[fi];
                if (!f.alive) continue;
                for (int k = 0; k < 3; ++k)
                    if (f.v[k] != v) neighbors[v].insert(f.v[k]);
            }
        }

        // Re-evaluate only contractions touching the changed vertex.
        std::vector<int> local_neighbors(neighbors[keep].begin(), neighbors[keep].end());
        for (int n : local_neighbors)
            push_candidate(keep, n);
    }

    if (live_faces == original_face_count)
        return;

    // Rebuild the public mesh objects from the contracted indexed mesh.
    std::vector<bool> vertex_used(vertex_count, false);
    for (const Face &face : faces)
        if (face.alive)
            for (int k = 0; k < 3; ++k)
                vertex_used[face.v[k]] = true;

    std::vector<int> remap(vertex_count, -1);
    std::vector<Vertex *> new_vertices;
    for (int i = 0; i < vertex_count; ++i)
    {
        if (!vertex_alive[i] || !vertex_used[i]) continue;
        Vertex *v = new Vertex;
        v->position = glm::vec3(positions[i]);
        v->index = new_vertices.size();
        remap[i] = static_cast<int>(new_vertices.size());
        new_vertices.push_back(v);
    }

    std::vector<Triangle *> new_triangles;
    for (const Face &face : faces)
    {
        if (!face.alive) continue;
        Triangle *triangle = new Triangle;
        for (int k = 0; k < 3; ++k)
            triangle->vertices[k] = new_vertices[remap[face.v[k]]];
        triangle->index = new_triangles.size();
        new_triangles.push_back(triangle);
        for (Vertex *v : triangle->vertices)
            v->triangles.push_back(triangle);
    }

    std::vector<Edge *> new_edges;
    if (!build_edges(new_triangles, &new_edges))
    {
        for (Vertex *v : new_vertices) delete v;
        for (Triangle *t : new_triangles) delete t;
        return;
    }

    for (Vertex *v : vertices) delete v;
    for (Edge *e : edges) delete e;
    for (Triangle *t : triangles) delete t;

    vertices.swap(new_vertices);
    edges.swap(new_edges);
    triangles.swap(new_triangles);
    compute_properties();

    printf("[QEM] Simplified %zu -> %zu faces (target %zu).\n",
           original_face_count, triangles.size(), target_face_count);
}


void Mesh::compute_properties()
{
	for (Triangle *t : triangles)
		t->compute_normal_and_area();
	for (Vertex *v : vertices)
		v->compute_normal();

     // Compute the centroid of the object's bounding box.
    if (vertices.empty())
    {
        centroid = glm::vec3(0.0f);
        radius = 0.0f;
        model = glm::mat4(1.0f);
        return;
    }

    glm::vec3 min_pos = vertices[0]->position;
    glm::vec3 max_pos = vertices[0]->position;

    for (Vertex *v : vertices)
    {
        min_pos = glm::min(min_pos, v->position);
        max_pos = glm::max(max_pos, v->position);
    }

    centroid = (min_pos + max_pos) * 0.5f;

    // Compute the radius as the maximum distance from the centroid.
    radius = 0.0f;

    for (Vertex *v : vertices)
    {
        float distance = glm::length(v->position - centroid);
        radius = glm::max(radius, distance);
    }

    // Center the model at the origin and scale its bounding sphere to radius 1.
    model = glm::mat4(1.0f);

    if (radius > 0.0f)
    {
        model = glm::scale(model, glm::vec3(1.0f / radius));
        model = glm::translate(model, -centroid);
    }
}

Mesh::Mesh(const char *file) :
	radius(1.0f),
	centroid(0.0f)
{
	if (!read_ply_file(file, &vertices, &triangles))
		exit(1);

	if (!build_edges(triangles, &edges))
		exit(1);

	compute_properties();
}

Mesh::~Mesh()
{
	for (Vertex *v : vertices)
		delete v;

	for (Edge *e : edges)
		delete e;

	for (Triangle *t : triangles)
		delete t;
}
