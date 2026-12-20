// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <box2d/box2d.h>
#include <quickjs.h>
#include "fixed-step.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace act
{
class Physics
{
	static constexpr float ppm = 100, dt = float(FixedStep::seconds);
	static constexpr unsigned capacity = 64;
	// Box2D retains a pointer to each token for contact events.
	std::array<uint32_t, capacity> tokens{};
	b2BodyId bodies[capacity]{};
	b2WorldId world{};
	uint32_t serial = 0;
	unsigned calls = 0, creates = 0;
	bool stepped = false, initialized = false;

	void clear()
	{
		if (B2_IS_NON_NULL(world))
			b2DestroyWorld(world);
		world = {};
		tokens.fill(0);
	}
	static JSValue number(JSContext *c, double x) { return JS_NewFloat64(c, x); }
	static JSValue error(JSContext *c, const char *message) { return JS_ThrowRangeError(c, "%s", message); }

public:
	~Physics() { clear(); }
	void begin()
	{
		calls = creates = 0;
		stepped = initialized = false;
	}
	// Only primitives cross this boundary. No JS property access while holding a body ID.
	JSValue invoke(JSContext *c, int n, JSValueConst *args, bool active)
	{
		if (++calls > 512 || n < 1 || n > 13)
			return error(c, "Limit physics calls to 512 per update");
		double v[13]{};
		for (int i = 0; i < n; i++) {
			if (!JS_IsNumber(args[i]) || JS_ToFloat64(c, &v[i], args[i]) < 0 || !std::isfinite(v[i]) ||
			    fabs(v[i]) > 4294967295.)
				return error(c, "Use finite physics parameters");
		}
		if (v[0] == 0 && n == 3) {
			if (initialized || fabs(v[1]) > 65536 || fabs(v[2]) > 65536)
				return error(c, "Create one world per update with bounded gravity");
			initialized = true;
			clear();
			auto def = b2DefaultWorldDef();
			def.gravity = {float(v[1]) / ppm, float(v[2]) / ppm};
			world = b2CreateWorld(&def);
			return JS_UNDEFINED;
		}
		if (B2_IS_NULL(world))
			return error(c, "Call physics.createWorld first");
		if (v[0] == 1 && n == 12) {
			if (v[1] < 0 || v[1] > 2)
				return error(c, "Unknown body type");
			auto type = int(v[1]);
			if (v[1] != type || fabs(v[2]) > 65536 || fabs(v[3]) > 65536 ||
			    v[4] < 2 || v[4] > 8192 || (v[5] != 0 && (v[5] < 2 || v[5] > 8192)) || fabs(v[6]) > 65536 ||
			    v[7] < 0 || v[7] > 1 || v[8] < 0 || v[8] > 1 || v[9] < 0.01 || v[9] > 100 ||
			    fabs(v[10]) > 10000 || fabs(v[11]) > 10000)
				return error(c, "Check shape, position, velocity and material ranges");
			if (++creates > capacity || serial == UINT32_MAX)
				return error(c, "Body creation limit reached");
			for (unsigned i = 0; i < capacity; ++i)
				if (!tokens[i]) {
					auto def = b2DefaultBodyDef();
					def.type = type == 0   ? b2_staticBody
						   : type == 1 ? b2_dynamicBody
							       : b2_kinematicBody;
					def.position = {float(v[2]) / ppm, float(v[3]) / ppm};
					def.rotation = b2MakeRot(float(v[6]));
					def.linearVelocity = {float(v[10]) / ppm, float(v[11]) / ppm};
					def.userData = &tokens[i];
					auto body = bodies[i] = b2CreateBody(world, &def);
					auto shape = b2DefaultShapeDef();
					shape.material.friction = float(v[7]);
					shape.material.restitution = float(v[8]);
					shape.density = float(v[9]);
					shape.enableContactEvents = true;
					if (v[5] == 0) {
						b2Circle circle{{0, 0}, float(v[4]) / (2 * ppm)};
						b2CreateCircleShape(body, &shape, &circle);
					} else {
						auto rect = b2MakeBox(float(v[4]) / (2 * ppm), float(v[5]) / (2 * ppm));
						b2CreatePolygonShape(body, &shape, &rect);
					}
					tokens[i] = ++serial;
					return JS_NewUint32(c, tokens[i]);
				}
			return error(c, "Destroy unused bodies before exceeding 64");
		}
		if (v[0] == 2 && n == 1) {
			if (!active || stepped)
				return error(c, "Call physics.step once in update");
			stepped = true;
			b2World_Step(world, dt, 4);
			for (unsigned i = 0; i < capacity; ++i)
				if (tokens[i]) {
					auto p = b2Body_GetPosition(bodies[i]);
					if (!(fabs(p.x) <= 1310.72f && fabs(p.y) <= 1310.72f))
						return error(c, "Destroy bodies leaving the simulation area");
				}
			const auto events = b2World_GetContactEvents(world);
			auto result = JS_NewObjectProto(c, JS_NULL);
			auto token = [](b2ShapeId id) {
				return *static_cast<const uint32_t *>(b2Body_GetUserData(b2Shape_GetBody(id)));
			};
			for (int i = 0; i < events.beginCount; ++i) {
				auto &e = events.beginEvents[i];
				JS_SetPropertyUint32(c, result, 2 * i, JS_NewUint32(c, token(e.shapeIdA)));
				JS_SetPropertyUint32(c, result, 2 * i + 1, JS_NewUint32(c, token(e.shapeIdB)));
			}
			JS_SetPropertyStr(c, result, "length", JS_NewInt32(c, events.beginCount * 2));
			return result;
		}
		if (v[1] < 1)
			return error(c, "Invalid body ID");
		auto slot = std::find(tokens.begin(), tokens.end(), uint32_t(v[1]));
		if (slot == tokens.end() || v[1] != *slot)
			return error(c, "Use a live body in the current world");
		auto id = bodies[slot - tokens.begin()];
		if (v[0] == 3 && n == 2) {
			b2DestroyBody(id);
			*slot = 0;
		} else if (v[0] == 4 && n == 2) {
			auto pos = b2Body_GetPosition(id), vel = b2Body_GetLinearVelocity(id);
			auto obj = JS_NewObjectProto(c, JS_NULL);
			auto field = [&](const char *key, double x) { JS_SetPropertyStr(c, obj, key, number(c, x)); };
			field("x", pos.x * ppm);
			field("y", pos.y * ppm);
			field("angle", b2Rot_GetAngle(b2Body_GetRotation(id)));
			field("vx", vel.x * ppm);
			field("vy", vel.y * ppm);
			field("angularVelocity", b2Body_GetAngularVelocity(id));
			return obj;
		} else if (v[0] == 5 && n == 5 && fabs(v[2]) <= 65536 && fabs(v[3]) <= 65536 && fabs(v[4]) <= 65536) {
			b2Body_SetTransform(id, {float(v[2]) / ppm, float(v[3]) / ppm}, b2MakeRot(float(v[4])));
			b2Body_SetAwake(id, true);
		} else if (v[0] == 6 && n == 5 && fabs(v[2]) <= 10000 && fabs(v[3]) <= 10000 && fabs(v[4]) <= 40) {
			b2Body_SetLinearVelocity(id, {float(v[2]) / ppm, float(v[3]) / ppm});
			b2Body_SetAngularVelocity(id, float(v[4]));
		} else if (v[0] == 7 && n == 4 && fabs(v[2]) <= 10000 && fabs(v[3]) <= 10000) {
			b2Body_ApplyLinearImpulseToCenter(id, {float(v[2]) / ppm, float(v[3]) / ppm}, true);
		} else
			return error(c, "Check pose, velocity or impulse bounds");
		return JS_UNDEFINED;
	}
};

constexpr char physicsApi[] = R"JS(
(native => {
  const types = Object.freeze({__proto__:null,static:0,dynamic:1,kinematic:2});
  return Object.freeze({
    createWorld({gravityX=0,gravityY=980}={}) { native(0,gravityX,gravityY); },
    createBody({type="dynamic", x=0,y=0,width,height,radius,angle=0,
                friction=0.5,restitution=0,density=1,vx=0,vy=0}) {
      if (radius !== undefined) {
        if(typeof radius!=="number" || width!==undefined || height!==undefined)
          throw TypeError("Use radius alone for circles");
        width=2*radius; height=0;
      } else if (!height) throw TypeError("Set width and height for rectangles");
      return native(1,types[type],x,y,width,height,angle,friction,restitution,density,vx,vy);
    },
    step() {
      const pairs=native(2), contacts=[];
      for(let i=0;i<pairs.length;i+=2) contacts.push({a:pairs[i], b:pairs[i+1]});
      return contacts;
    },
    destroyBody(id) { native(3,id); },
    state(id) { return native(4,id); },
    setTransform(id,x,y,angle=0) { native(5,id,x,y,angle); },
    setVelocity(id,vx,vy,angularVelocity=0) { native(6,id,vx,vy,angularVelocity); },
    impulse(id,x,y) { native(7,id,x,y); }
  });
})
)JS";
} // namespace act
