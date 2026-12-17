/*!
@file
@author Verox (verox.averre@gmail.com)
@author Nou (korewananda@gmail.com)
@author Glowbal (thomasskooi@live.nl)
@author Dedmen (dedmen@dedmen.de)

@brief Inventory functions.

These are used to Manipulate Player or Vehicle Inventories.

https://github.com/NouberNou/intercept
*/
#pragma once
#include "shared/client_types.hpp"

using namespace intercept::types;

namespace intercept {
    namespace sqf {

        struct rv_magazine_ammo {
            sqf_string name;
            int count;

            explicit rv_magazine_ammo(const game_value &from_gv_) : name(from_gv_[0]),
                                                           count(from_gv_[1]) {}

            operator game_value() const {
                return game_value({name, static_cast<float>(count)});
            }
        };

        struct rv_magazine_ammo_full : rv_magazine_ammo {
            bool loaded;
            int type;
            sqf_string location;

            explicit rv_magazine_ammo_full(const game_value &from_gv_) : rv_magazine_ammo(from_gv_),
                                                                loaded(from_gv_[2]),
                                                                type(from_gv_[3]),
                                                                location(from_gv_[4]) {}

            rv_magazine_ammo_full(const rv_magazine_ammo &from_mag_) : rv_magazine_ammo(from_mag_),
                                                                       loaded(false),
                                                                       type(-1) {}

            operator game_value() const {
                return game_value({name,
                                   static_cast<float>(count),
                                   loaded,
                                   static_cast<float>(type),
                                   location});
            }
        };

        struct rv_turret_magazine {

            explicit rv_turret_magazine(game_value gv_) : name(gv_[0]),turret_path(gv_[1]),count(gv_[2]),id(gv_[3]),creator(gv_[4]){}

            sqf_string name;
            rv_turret_path turret_path;
            int count;
            int id;
            object creator;  // player
        };
        struct rv_container {
            sqf_string type;
            object container;

            explicit rv_container(const game_value &from_gv_) : type(from_gv_[0]),
                                                       container(from_gv_[1]) {}
            operator game_value() const {
                return game_value({type, static_cast<game_value>(container)});
            }
        };
        struct rv_weapon_accessories {
            sqf_string silencer;
            sqf_string flashlight_laserpointer;
            sqf_string optics;
            sqf_string bipod;
            explicit rv_weapon_accessories(const game_value &gv_)
                : silencer(gv_[0]),
                  flashlight_laserpointer(gv_[1]),
                  optics(gv_[2]),
                  bipod(gv_[3]) {}
        };

        struct rv_weapon_state {
            sqf_string weapon;
            sqf_string muzzle;
            sqf_string mode;
            sqf_string magazine;
            float ammo_count;
            float round_reload_phase;
            float magazine_reload_phase;

            explicit rv_weapon_state(const game_value &ret_game_value_) : weapon(ret_game_value_[0]),
                                                                          muzzle(ret_game_value_[1]),
                                                                          mode(ret_game_value_[2]),
                                                                          magazine(ret_game_value_[3]),
                                                                          ammo_count(ret_game_value_[4]),
                                                                          round_reload_phase(ret_game_value_[5]),
                                                                          magazine_reload_phase(ret_game_value_[6]) {}
        };

        struct rv_magazine {
            sqf_string name;    // returns "" if invalid/not loaded
            sqf_string muzzle;  // returns "" if invalid
            int ammo;           // returns -1 if invalid/not loaded
            int max_ammo;       // returns -1 if invalid
            rv_magazine(const game_value &ret_game_value_) : name(ret_game_value_.size() > 0 ? sqf_string(ret_game_value_[0]) : sqf_string(""sv)),
                                                             ammo(ret_game_value_.size() > 1 ? (int)ret_game_value_ [1] : -1),
                                                             muzzle(ret_game_value_.size() > 2 ? sqf_string(ret_game_value_[2]) : sqf_string(""sv)),
                                                             max_ammo(ret_game_value_.size() > 3 ? (int)ret_game_value_[3] : -1) {}

            explicit operator game_value() const {
                // game_value cast is only needed for addWeaponWithAttachmentsCargo, and it only needs 'name' and 'ammo'
                return game_value({name, ammo}); 
            }
        };

        struct rv_weapon_items {
            sqf_string weapon;
            sqf_string muzzle;
            sqf_string laser;
            sqf_string optics;
            rv_magazine primary_magazine;
            rv_magazine secondary_magazine;
            sqf_string bipod;

            rv_weapon_items(const game_value &ret_game_value_) : weapon(ret_game_value_[0]),
                                                                 muzzle(ret_game_value_[1]),
                                                                 laser(ret_game_value_[2]),
                                                                 optics(ret_game_value_[3]),
                                                                 primary_magazine(ret_game_value_[4]),
                                                                 secondary_magazine(ret_game_value_[5]),
                                                                 bipod(ret_game_value_[6]) {}

            explicit operator game_value() const {
                return game_value({weapon, muzzle, laser, optics, game_value(primary_magazine), game_value(secondary_magazine), bipod});
            }
        };

        struct rv_throwable {
            sqf_string magazine_name;
            sqf_string muzzle_name;
            float world_id;
            float creator_id;
            explicit rv_throwable(const game_value &gv_) : magazine_name(static_cast<sqf_string>(gv_[0])),
                                                           muzzle_name(static_cast<sqf_string>(gv_[1])),
                                                           world_id{gv_[2][0]},
                                                           creator_id{gv_[2][1]} {}
        };


        /* potential namespace: items, inventory, campaign */
        void add_item_pool(sqf_string_const_ref item_name_, int item_count_);
        void add_magazine_pool(sqf_string_const_ref mag_name_, int mag_count_);
        void add_backpack_cargo(const object &vehicle_, sqf_string_const_ref packClassName_, int count_);
        void add_backpack_cargo_global(const object &vehicle_, sqf_string_const_ref packClassName_, int count_);
        void add_item_cargo(const object &object_, sqf_string_const_ref item_, int count_);
        void add_item_cargo_global(const object &object_, sqf_string_const_ref item_, int count_);
        void add_magazine(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_magazine_ammo_cargo(const object &obj_, sqf_string_const_ref classname_, int quantity_, int ammocount_);
        void add_magazine_cargo(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_magazine_cargo_global(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_magazines(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_magazine_turret(const object &obj_, sqf_string_const_ref classname_, rv_turret_path turret_path_, int ammocount_);
        void add_magazines_turret(const object &obj_, sqf_string_const_ref classname_, rv_turret_path turret_path_, int count_);
        void add_weapon_turret(const object &obj_, sqf_string_const_ref classname_, rv_turret_path turret_path_);
        void add_weapon_cargo(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_weapon_cargo_global(const object &obj_, sqf_string_const_ref classname_, int count_);
        void add_weapon_item(const object &obj_, sqf_string_const_ref weapon_name_, sqf_string_const_ref item_name_);
        void add_weapon_item(const object &obj_, sqf_string_const_ref weapon_name_, sqf_string_const_ref item_name_, int ammo_count_);
        void add_weapon_item(const object &obj_, sqf_string_const_ref weapon_name_, sqf_string_const_ref item_name_, int ammo_count_, sqf_string_const_ref muzzle_name_);
        void add_weapon_with_attachments_cargo(const object& obj_, const rv_weapon_items& weapon_items_, size_t count_);
        void add_weapon_with_attachments_cargo_global(const object &obj_, const rv_weapon_items &weapon_items_, size_t count_);
        sqf_return_string_list magazine_cargo(const object &obj_);
        sqf_return_string_list magazines(const object &obj_);
        std::vector<rv_turret_magazine> magazines_all_turrets(const object &obj_);
        std::vector<rv_magazine_ammo> magazines_ammo(const object &obj_);
        std::vector<rv_magazine_ammo> magazines_ammo_cargo(const object &obj_);
        std::vector<rv_magazine_ammo_full> magazines_ammo_full(const object &obj_);
        sqf_return_string_list magazines_detail(const object &obj_);
        sqf_return_string_list magazines_detail_backpack(const object &obj_);
        sqf_return_string_list magazines_detail_uniform(const object &obj_);
        sqf_return_string_list magazines_detail_vest(const object &obj_);

        sqf_return_string_list backpack_cargo(const object &box_);
        sqf_return_string_list backpack_items(const object &unit_);
        sqf_return_string_list backpack_magazines(const object &unit_);
        bool can_add(const object &obj_, sqf_string_const_ref classname_);
        bool can_add(const object &obj_, sqf_string_const_ref classname_, int count_);
        bool can_add(sqf_string_const_ref weapon_, sqf_string_const_ref mag_or_item_);
        bool can_add(sqf_string_const_ref weapon_, sqf_string_const_ref mag_or_item_, sqf_string_const_ref muzzle_or_slot_);
        bool can_add_item_to_backpack(const object &obj_, sqf_string_const_ref classname_);
        bool can_add_item_to_backpack(const object &obj_, sqf_string_const_ref classname_, int count_);
        bool can_add_item_to_uniform(const object &obj_, sqf_string_const_ref classname_);
        bool can_add_item_to_uniform(const object &obj_, sqf_string_const_ref classname_, int count_);
        bool can_add_item_to_vest(const object &obj_, sqf_string_const_ref classname_);
        bool can_add_item_to_vest(const object &obj_, sqf_string_const_ref classname_, int count_);
        /* potential namespace: magazine, items, inventory */
        sqf_return_string current_magazine_detail(const object &veh_);

        void clear_all_items_from_backpack(const object &unit_);
        void clear_backpack_cargo(const object &box_);
        void clear_backpack_cargo_global(const object &box_);
        void clear_item_cargo(const object &box_);
        void clear_item_cargo_global(const object &box_);
        void clear_magazine_cargo(const object &veh_);
        void clear_magazine_cargo_global(const object &veh_);
        void clear_weapon_cargo(const object &veh_);
        void clear_weapon_cargo_global(const object &veh_);

        sqf_return_string_list handgun_magazine(const object &value_);
        sqf_return_string handgun_weapon(const object &value_);

        void remove_all_containers(const object &value_);
        void remove_all_handgun_items(const object &value_);
        void remove_all_items(const object &value_);
        void remove_all_items_with_magazines(const object &value_);
        void remove_all_magazines(const object &value_);
        void remove_all_magazines_turret(const object &vehicle_, rv_turret_path turret_path_);
        void remove_all_primary_weapon_items(const object &value_);
        void remove_all_weapons(const object &value_);
        void remove_backpack(const object &value_);
        void remove_backpack_global(const object &value_);
        void remove_goggles(const object &value_);
        void remove_headgear(const object &value_);
        void remove_uniform(const object &value_);
        void remove_vest(const object &value_);

        sqf_return_string uniform(const object &value_);
        object uniform_container(const object &value_);
        object unit_backpack(const object &value_);
        sqf_return_string vest(const object &value_);
        object vest_container(const object &value_);
        sqf_return_string backpack(const object &unit_);
        object backpack_container(const object &unit_);
        object first_backpack(const object &value_);

        void add_backpack(const object &value0_, sqf_string_const_ref value1_);
        void add_backpack_global(const object &value0_, sqf_string_const_ref value1_);
        void add_goggles(const object &value0_, sqf_string_const_ref value1_);
        void add_handgun_item(const object &value0_, sqf_string_const_ref value1_);
        void add_headgear(const object &value0_, sqf_string_const_ref value1_);
        void add_item(const object &value0_, sqf_string_const_ref value1_);
        void add_item_to_backpack(const object &value0_, sqf_string_const_ref value1_);
        void add_item_to_uniform(const object &value0_, sqf_string_const_ref value1_);
        void add_item_to_vest(const object &value0_, sqf_string_const_ref value1_);
        void add_magazine(const object &value0_, sqf_string_const_ref value1_);
        void add_magazine_global(const object &value0_, sqf_string_const_ref value1_);
        void add_primary_weapon_item(const object &value0_, sqf_string_const_ref value1_);
        void add_secondary_weapon_item(const object &value0_, sqf_string_const_ref value1_);
        void add_uniform(const object &value0_, sqf_string_const_ref value1_);
        void add_vest(const object &value0_, sqf_string_const_ref value1_);
        void add_weapon(const object &value0_, sqf_string_const_ref value1_);
        void add_weapon_global(const object &value0_, sqf_string_const_ref value1_);

        void assign_item(const object &value0_, sqf_string_const_ref value1_);
        bool has_weapon(const object &value0_, sqf_string_const_ref value1_);
        void link_item(const object &value0_, sqf_string_const_ref value1_);
        bool is_uniform_allowed(const object &value0_, sqf_string_const_ref value1_);

        void remove_handgun_item(const object &value0_, sqf_string_const_ref value1_);
        void remove_item(const object &value0_, sqf_string_const_ref value1_);
        void remove_item_from_backpack(const object &value0_, sqf_string_const_ref value1_);
        void remove_item_from_uniform(const object &value0_, sqf_string_const_ref value1_);
        void remove_item_from_vest(const object &value0_, sqf_string_const_ref value1_);
        void remove_items(const object &value0_, sqf_string_const_ref value1_);
        void remove_magazine_global(const object &value0_, sqf_string_const_ref value1_);
        void remove_magazines(const object &value0_, sqf_string_const_ref value1_);

        void remove_primary_weapon_item(const object &value0_, sqf_string_const_ref value1_);
        void remove_secondary_weapon_item(const object &value0_, sqf_string_const_ref value1_);
        void remove_weapon(const object &value0_, sqf_string_const_ref value1_);
        void remove_weapon_item(const object &unit_, sqf_string_const_ref muzzle_, sqf_string_const_ref magazine_);
        void remove_weapon_global(const object &value0_, sqf_string_const_ref value1_);
        void select_weapon(const object &unit_, sqf_string_const_ref muzzle_);
        bool select_weapon(const object &unit_, sqf_string_const_ref weapon_, sqf_string_const_ref muzzle_, sqf_string_const_ref fire_mode_);
        void unassign_item(const object &value0_, sqf_string_const_ref value1_);
        void unlink_item(const object &value0_, sqf_string_const_ref value1_);
        sqf_return_string_list items(const object &unit_);

        rv_throwable current_throwable(const object &unit_);

        std::vector<object> every_backpack(const object &container_);

        std::vector<rv_container> every_container(const object &container_);

        struct rv_cargo {
            sqf_return_string_list types;
            std::vector<float> amounts;

            explicit operator game_value() const {
                return game_value({types, amounts});
            }
        };

        rv_cargo get_backpack_cargo(const object &container_);
        rv_cargo get_item_cargo(const object &container_);
        rv_cargo get_magazine_cargo(const object &container_);
        rv_cargo get_weapon_cargo(const object &container_);
        sqf_return_string_list item_cargo(const object &container_);
        sqf_return_string_list weapon_cargo(const object &container_);
        sqf_return_string_list weapons(const object &unit_);
        sqf_return_string_list items_with_magazines(const object &unit_);
        sqf_return_string_list primary_weapon_items(const object &unit_);
        sqf_return_string_list primary_weapon_magazine(const object &unit_);
        sqf_return_string_list secondary_weapon_items(const object &unit_);
        sqf_return_string_list secondary_weapon_magazine(const object &unit_);
        std::vector<game_value> compatible_weapons(sqf_string_const_ref name_);

        std::vector<rv_weapon_items> weapons_items(const object &obj_);
        std::vector<rv_weapon_items> weapons_items(const object &obj_, bool inc_muzzles_);
        std::vector<rv_weapon_items> weapons_items_cargo(const object &veh_);
        std::vector<rv_weapon_items> weapons_items_cargo(const object &veh_, bool inc_muzzles_);
        struct rv_handgun_items {
            std::string silencer;
            std::string laser;
            std::string optics;
            std::string bipod;  //???

            explicit rv_handgun_items(const game_value &ret_game_value_) : silencer(ret_game_value_[0]),
                                                                           laser(ret_game_value_[1]),
                                                                           optics(ret_game_value_[2]),
                                                                           bipod(ret_game_value_[3]) {}

            explicit operator game_value() const {
                return game_value({silencer,
                                   laser,
                                   optics,
                                   bipod});
            }
        };

        rv_handgun_items handgun_items(const object &unit_);
        sqf_return_string_list soldier_magazines(const object &unit_);
        sqf_return_string_list vest_magazines(const object &unit_);
        sqf_return_string_list vest_items(const object &unit_);
        sqf_return_string_list uniform_magazines(const object &unit_);
        sqf_return_string_list uniform_items(const object &unit_);

        void remove_all_assigned_items(const object &obj_);
        void remove_all_assigned_items(const object &obj_, bool all_items_, bool inc_binocs_);
        sqf_return_string_list assigned_items(const object &unit_);
        sqf_return_string_list assigned_items(const object &unit_, bool all_items_, bool inc_bincos_);
        sqf_return_string current_magazine(const object &veh_);
        sqf_return_string current_muzzle(const object &gunner_);
        sqf_return_string current_weapon(const object &veh_);
        sqf_return_string current_weapon_mode(const object &gunner_);

        void load_magazine(const object &obj_, rv_turret_path turret_path_, sqf_string_const_ref weapon_name_, sqf_string_const_ref magazine_name_);

        struct rv_unit_description {
            std::string unit;
            std::string uniform;
            std::string vest;
            std::string backpack;

            rv_unit_description(const game_value &r_game_val)
                : unit(r_game_val[0]),
                  uniform(r_game_val[1]),
                  vest(r_game_val[2]),
                  backpack(r_game_val[3]) {}
        };

        rv_unit_description get_description(const object &unit_);

        float load(const object &value_);
        float load_abs(const object &value_);
        float load_backpack(const object &value_);
        float load_uniform(const object &value_);
        float load_vest(const object &value_);

        sqf_return_string secondary_weapon(const object &value_);
        sqf_return_string primary_weapon(const object &value_);

        void remove_magazine(const object &target_, sqf_string_const_ref magazine_);
        void remove_magazines_turret(const object &target_, sqf_string_const_ref magazine_, rv_turret_path turret_path_);
        void remove_magazine_turret(const object &target_, sqf_string_const_ref magazine_, rv_turret_path turret_path_);
        //Unimplemented in Engine - Arguments are nonsense
        void remove_weapon_attachment_cargo(const object &target_, const std::vector<game_value> &arg);
        //Unimplemented in Engine - Arguments are nonsense
        void remove_weapon_cargo(const object &target_, const std::vector<game_value> &arg);
        void remove_weapon_turret(const object &target_, sqf_string_const_ref weapon_name_, rv_turret_path turret_path_);
        void set_ammo(const object &target_, sqf_string_const_ref weapon_, int count);

        struct rv_magazine_info {
            std::string magazine;
            int ammo;
            int count;

            rv_magazine_info(const game_value &ret_game_value_) : magazine(ret_game_value_.size() > 0 ? ret_game_value_[0] : ""),
                                                                  ammo(ret_game_value_.size() > 2 ? static_cast<int>(ret_game_value_[1]) : -1),
                                                                  count(ret_game_value_.size() > 2 ? static_cast<int>(ret_game_value_[2]) : (ret_game_value_.size() > 0 ? static_cast<int>(ret_game_value_[1]) : -1)) {}

            rv_magazine_info() {
                ammo = count = -1;
            }

            operator game_value() const {
                if (ammo != -1) {
                    return game_value({magazine,
                                       static_cast<float>(ammo),
                                       static_cast<float>(count)});
                } else if (count != -1) {
                    return game_value({magazine,
                                       static_cast<float>(count)});
                } else {
                    return game_value({});
                }
            }
            bool operator==(const rv_magazine_info& other) const {
                return
                    magazine == other.magazine &&
                    ammo == other.ammo &&
                    count == other.count;
            }
            void clear() {
                magazine.clear();
                ammo = -1;
                count = -1;
            }
        };

        struct rv_weapon_info {  //#TODO It would be better to store these as r_strings
            std::string weapon;
            std::string silencer;
            std::string laser;
            std::string optics;
            rv_magazine_info primary_muzzle_magazine;
            rv_magazine_info secondary_muzzle_magazine;
            std::string bipod;

            rv_weapon_info() = default;

            rv_weapon_info(const game_value &ret_game_value_) {
                if (ret_game_value_.size() > 0) {
                    weapon = static_cast<std::string>(ret_game_value_[0]);
                    silencer = static_cast<std::string>(ret_game_value_[1]);
                    laser = static_cast<std::string>(ret_game_value_[2]);
                    optics = static_cast<std::string>(ret_game_value_[3]);
                    primary_muzzle_magazine = ret_game_value_[4];
                    secondary_muzzle_magazine = ret_game_value_[5];
                    bipod = static_cast<std::string>(ret_game_value_[6]);
                } else {
                    weapon = "";
                }
            }

            explicit operator game_value() const {
                if (!weapon.empty()) {
                    return game_value({weapon,
                                       silencer,
                                       laser,
                                       optics,
                                       primary_muzzle_magazine,
                                       secondary_muzzle_magazine,
                                       bipod});
                } else {
                    return game_value({});
                }
            }

            bool operator==(const rv_weapon_info& other) const {
                return
                    weapon == other.weapon &&
                    silencer == other.silencer &&
                    laser == other.laser &&
                    optics == other.optics &&
                    primary_muzzle_magazine == other.primary_muzzle_magazine &&
                    secondary_muzzle_magazine == other.secondary_muzzle_magazine &&
                    bipod == other.bipod;
            }
            void clear() {
                weapon.clear();
                silencer.clear();
                laser.clear();
                optics.clear();
                primary_muzzle_magazine.clear();
                secondary_muzzle_magazine.clear();
                bipod.clear();
            }
        };

        struct rv_container_info {
            std::string container;
            std::vector<rv_magazine_info> items;

            rv_container_info() = default;

            rv_container_info(const game_value &ret_game_value_) {
                if (ret_game_value_.size() > 0) {
                    container = static_cast<std::string>(ret_game_value_[0]);
                    auto &arr = ret_game_value_[1].to_array();
                    items.reserve(arr.size());
                    for (auto &it : arr)
                        items.emplace_back(it);
                } else {
                    container = "";
                }
            }

            explicit operator game_value() const {
                if (!container.empty()) {
                    return game_value({container,
                                       auto_array<game_value>(items.begin(), items.end())});
                } else {
                    return game_value({});
                
                }
            }

            bool operator==(const rv_container_info& other) const {
                return
                    container == other.container &&
                    items == other.items;
            }
             void clear() {
                 container.clear();
                 items.clear();
            }

        };

        struct rv_unit_loadout {
            rv_weapon_info primary;
            rv_weapon_info secondary;
            rv_weapon_info handgun;
            rv_container_info uniform;
            rv_container_info vest;
            rv_container_info backpack;
            std::string headgear;
            std::string facewear;
            rv_weapon_info binocular;
            std::vector<std::string> assigned_items;
            
            rv_unit_loadout() = default;

            rv_unit_loadout(const game_value &ret_game_value_) {
                if (ret_game_value_.size() == 0) return;
                primary = ret_game_value_[0];
                secondary = ret_game_value_[1];
                handgun = ret_game_value_[2];
                uniform = ret_game_value_[3];
                vest = ret_game_value_[4];
                backpack = ret_game_value_[5];
                headgear = static_cast<std::string>(ret_game_value_[6]);
                facewear = static_cast<std::string>(ret_game_value_[7]);
                binocular = ret_game_value_[8];
                auto &_tmp = ret_game_value_[9].to_array();
                assigned_items = std::vector<std::string>(_tmp.begin(), _tmp.end());
            }

            explicit operator game_value() const {
                return game_value({static_cast<game_value>(primary),
                                   static_cast<game_value>(secondary),
                                   static_cast<game_value>(handgun),
                                   static_cast<game_value>(uniform),
                                   static_cast<game_value>(vest),
                                   static_cast<game_value>(backpack),
                                   headgear,
                                   facewear,
                                   static_cast<game_value>(binocular),
                                   auto_array<game_value>(assigned_items.begin(), assigned_items.end())});
            }

            bool operator==(const rv_unit_loadout& other) const {
                return
                    primary == other.primary &&
                    secondary == other.secondary &&
                    handgun == other.handgun &&
                    uniform == other.uniform &&
                    vest == other.vest &&
                    backpack == other.backpack &&
                    headgear == other.headgear &&
                    facewear == other.facewear &&
                    binocular == other.binocular &&
                    assigned_items == other.assigned_items;
            }
            void clear() {
                primary.clear();
                secondary.clear();
                handgun.clear();
                uniform.clear();
                vest.clear();
                backpack.clear();
                headgear.clear();
                facewear.clear();
                binocular.clear();
                assigned_items.clear();
            }
        };

        /// @brief you can cast this to intercept::sqf::rv_unit_loadout to easily parse it
        game_value get_unit_loadout(const object &obj_);
        game_value get_unit_loadout(const config &cfg_);
        game_value get_unit_loadout(sqf_string_const_ref cfg_);
        void set_unit_loadout(const object &obj_, const rv_unit_loadout &loadout_, bool rearm_ = false);
        void set_unit_loadout(const object &obj_, const game_value &loadout_, bool rearm_ = false);
        void set_unit_loadout(const object &obj_, const config &cfg_);
        void set_unit_loadout(const object &obj_, sqf_string_const_ref cfg_);

        //inventory
        rv_weapon_accessories weapon_accessories(const object &unit_, sqf_string_const_ref weapon_class_);
        rv_weapon_accessories weapon_accessories_cargo(const object &container_, int weapon_id_, int creator_id_);
        sqf_return_string_list magazines_turret(const object &vehicle_, rv_turret_path turret_path_);
        int magazine_turret_ammo(sqf_string_const_ref magazine_class_, rv_turret_path turret_path_);
        void set_magazine_turret_ammo(const object &vehicle_, sqf_string_const_ref magazine_class_, int ammo_count_, rv_turret_path turret_path_);
        void set_vehicle_ammo(const object &value0_, float value1_);
        void set_vehicle_ammo_def(const object &value0_, float value1_);

        void set_fuel_cargo(const object &value0_, float value1_);
        void set_repair_cargo(const object &value0_, float value1_);
        void pick_weapon_pool(const object &value_);
        void put_weapon_pool(const object &value_);
        float query_items_pool(sqf_string_const_ref value_);
        float query_magazine_pool(sqf_string_const_ref value_);
        float query_weapon_pool(sqf_string_const_ref value_);
        float ammo(const object &value0_, sqf_string_const_ref value1_);
        void force_add_uniform(const object &value0_, sqf_string_const_ref value1_);
        void set_ammo_cargo(const object &value0_, float value1_);
        void add_weapon_pool(sqf_string_const_ref weapon_name_, int count_);
        sqf_return_string current_magazine_detail_turret(const object &vehicle_, rv_turret_path turret_path_);
        sqf_return_string current_magazine_turret(const object &vehicle_, rv_turret_path turret_path_);
        sqf_return_string current_weapon_turret(const object &vehicle_, rv_turret_path turret_path_);
        sqf_return_string_list get_artillery_ammo(const std::vector<object> &units_);

        void clear_item_pool();
        void clear_magazine_pool();
        void clear_weapon_pool();

        sqf_return_string binocular(const object &unit_);

        float gear_idcammo_count(float value_);

        float get_ammo_cargo(const object &value_);

        float get_fuel_cargo(const object &value_);
        float get_repair_cargo(const object &value_);
        sqf_return_string goggles(const object &value_);
        sqf_return_string headgear(const object &value_);
        sqf_return_string hmd(const object &value_);

        rv_weapon_state weapon_state(const object &unit_);
        rv_weapon_state weapon_state(const object &unit_, sqf_string_const_ref muzzle_);
        rv_weapon_state weapon_state(const object &vehicle_, rv_turret_path turret_path_, std::optional<sqf_return_string> weapon_ = std::optional<sqf_return_string>());
        std::pair<float, float> backpack_space_for(const object &backpack_, sqf_string_const_ref weapon_);
        void add_binocular_item(const object &unit_, sqf_string_const_ref classname_);
        void lock_inventory(const object &vehicle_, bool locked_);
        void remove_binocular_item(const object &unit_, sqf_string_const_ref classname_);
        rv_weapon_accessories binocular_items(const object &unit_);
        sqf_return_string binocular_magazine(const object &unit_);
        bool locked_inventory(const object &vehicle_);
        void remove_all_binocular_items(const object &unit_);
        void remove_all_secondary_weapon_items(const object &unit_);
        sqf_return_string_list backpacks(const object &unit_);

        rv_hashmap unique_unit_items(const object &unit_);
        rv_hashmap unique_unit_items_filtered(const object &unit_, int weapons_items_ = 2, int uniform_items_ = 2, int vest_items = 2, int backpack_items_ = 2, int assigned_items_ = 2);

        bool is_throwable(sqf_string_const_ref class_);
        std::vector<rv_throwable> throwables(const object &unit_);
        bool select_throwable(const object& unit_, sqf_string_const_ref muzzle_);
    }  // namespace sqf
}  // namespace intercept
