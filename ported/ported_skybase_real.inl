// The skybase: the two shops, each one of the game's own stores: every piece where the game has it, the shell with its floor, walls and ceiling too, all in
// ported_skybase_base_data.inl. Included by ported_skybase_room.inl. Here: where each stands, who works where, where you stand to buy.
Vector3 v3(float x, float y, float z);
struct StoreAt { float x, y; };  // the store's own zero in the hall's measure
constexpr StoreAt kStoreAt[2] = {kOwn ? StoreAt{10.8f, -4.5f} : StoreAt{-22.301f, -1.809f}, kOwn ? StoreAt{2.75f, -11.12f} : StoreAt{-27.243f, 9.537f}};
constexpr float kStoreYaw = kOwn ? 180.f : 80.54f;  // how both are turned: 0 their fronts look to -y
// Where whoever works there stands, and where you stand to buy: the store's own places for both (its scenario points)
constexpr Vector3 kClerkAt[2] = {{kOwn ? 11.73f : -28.895f, kOwn ? -11.03f : -1.653f, 1.03f}, {kOwn ? 1.07f : -27.036f, kOwn ? -11.19f : 11.206f, 1.03f}},
    kBuyAt[2] = {{kOwn ? 12.23f : -27.695f, kOwn ? -9.73f : -2.360f, 1.03f}, {kOwn ? 1.155f : -25.612f, kOwn ? -9.73f : 10.882f, 1.03f}};
constexpr float kClerkYaw = kStoreYaw - 180.f, kBuyYaw = kStoreYaw;
Vector3 inStore(int store, const Vector3& r) {  // in the store's own measure: x along its front, y into it
    const float c = std::cos(kStoreYaw * kDeg), s = std::sin(kStoreYaw * kDeg), x = r.x - kStoreAt[store].x, y = r.y - kStoreAt[store].y;
    return v3(x * c + y * s, -x * s + y * c, r.z);
}
bool atCounter(int store, const Vector3& r) {  // before it, near who sells
    const Vector3 a = inStore(store, r), b = inStore(store, kBuyAt[store]);
    return std::fabs(a.x - b.x) < 1.4f && a.y > b.y - 1.2f && a.y < b.y + 0.7f && std::fabs(r.z - 1.f) < 0.8f;
}
bool inShops(const Vector3& r) {
    if (kOwn) return false;  // open bays of the hall
    if (r.z < -0.6f || r.z > 3.7f) return false;
    if (r.x > -22.2f && r.x < -15.8f && r.y > 6.6f && r.y < 11.4f) return true;  // the way through the stone wall to the clothes shop
    const Vector3 a = inStore(0, r), b = inStore(1, r);
    return (a.x > -4.6f && a.x < 4.8f && a.y > -1.0f && a.y < 8.4f) || (b.x > -2.8f && b.x < 2.9f && b.y > -7.0f && b.y < 1.7f);
}
