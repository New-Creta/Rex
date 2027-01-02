#include "pokemon/old_code/player_character.h"
#include "pokemon/system/game_input.h"

#include "rex_engine/engine/asset_db.h"
#include "rex_engine/input/active_input_mappings.h"

#include "rex_engine/gfx/graphics.h"

namespace pokemon
{
	DEFINE_LOG_CATEGORY(LogPlayerCharacter);

	namespace
	{
		rsl::string_view UpIdleAnim			= "up_idle";
		rsl::string_view DownIdleAnim		= "down_idle";
		rsl::string_view LeftIdleAnim		= "left_idle";
		rsl::string_view RightIdleAnim	= "right_idle";

		rsl::string_view UpWalkAnim			= "up_walk";
		rsl::string_view DownWalkAnim		= "down_walk";
		rsl::string_view LeftWalkAnim		= "left_walk";
		rsl::string_view RightWalkAnim	= "right_walk";

		// A single step moves the player 1 square (16 pixels).
		// Like the original (wWalkCounter in pokered), a step takes 8 ticks, moving 2 pixels every tick
		// The player is ticked once per iteration of the overworld loop, which is every 2 frames
		constexpr s8 g_walk_speed = 2;
		constexpr s32 g_num_frames_per_step = 8;
	}

	PlayerCharacter::PlayerCharacter()
		: m_input_mappings(nullptr)
		, m_animated_sprite(nullptr)
		, m_pos()
		, m_facing_direction(rex::Direction::South)
		, m_speed(g_walk_speed)
		, m_movement_state(PlayerMovementState::Idle)
		, m_walk_counter(0)
	{
		init_input();
		init_sprite();
	}

	PlayerCharacter::~PlayerCharacter()
	{
		rex::active_input_mappings::instance()->remove(m_input_mappings);
	}

	void PlayerCharacter::tick()
	{
		rsl::scopeguard tick_anim = [this]() { m_animated_sprite->tick(m_pos); };

		// the position and facing direction is determined by the character, but animation and collision can influence it

		// In between steps. If the player still wants to walk, start the next step right away
		// so walking continuously never stalls a frame between steps
		if (m_walk_counter == 0)
		{
			if (m_movement_state != PlayerMovementState::Walking)
			{
				// The player doesn't need to move, fall back to the idle animations
				finish_movement();
				return;
			}

			m_walk_counter = g_num_frames_per_step;
		}

		// A step is always finished once started, so the player always ends up aligned to the grid
		// However that does not mean the position needs to be updated
		// as it's possible the player is walking into a wall
		if (will_collide())
		{
			play_collision_sound();
		}
		else
		{
			continue_movement();
		}

		--m_walk_counter;
	}
	void PlayerCharacter::init_input()
	{
		m_input_mappings = rex::asset_db::instance()->load<rex::InputMapping>("Pokemon/inputs/player_input.json");

		m_input_bindings[0] = m_input_mappings->bind_action(input_actions::g_walk_up,		[this](const rex::KeyState& /*info*/) { move_up();		});
		m_input_bindings[1] = m_input_mappings->bind_action(input_actions::g_walk_down,	[this](const rex::KeyState& /*info*/) { move_down();	});
		m_input_bindings[2] = m_input_mappings->bind_action(input_actions::g_walk_left,	[this](const rex::KeyState& /*info*/) { move_left();	});
		m_input_bindings[3] = m_input_mappings->bind_action(input_actions::g_walk_right,	[this](const rex::KeyState& /*info*/) { move_right(); });

		m_input_bindings[4] = m_input_mappings->bind_action(input_actions::g_idle_up,		[this](const rex::KeyState& /*info*/) { go_idle(); });
		m_input_bindings[5] = m_input_mappings->bind_action(input_actions::g_idle_down,	[this](const rex::KeyState& /*info*/) { go_idle(); });
		m_input_bindings[6] = m_input_mappings->bind_action(input_actions::g_idle_left,	[this](const rex::KeyState& /*info*/) { go_idle(); });
		m_input_bindings[7] = m_input_mappings->bind_action(input_actions::g_idle_right,	[this](const rex::KeyState& /*info*/) { go_idle(); });

		rex::active_input_mappings::instance()->add("player_character", m_input_mappings);
	}
	void PlayerCharacter::init_sprite()
	{
		m_animated_sprite = rex::asset_db::instance()->load<rex::AnimatedSprite>("pokemon/anim_states/player.json");
		m_animated_sprite->set_animation(DownIdleAnim);
	}

	void PlayerCharacter::move(rex::Direction direction, rsl::string_view idleAnim, rsl::string_view walkAnim)
	{
		// a walk that just sarted can't be interrrupted, wait until it can be before handling new movement
		if (!m_animated_sprite->can_be_interrupted())
		{
			return;
		}

		// If we're moving already but not in the direction indicate by the direction for this func
		// then do not do anything as we have to finish our walking animation before we're allowed to process input
		if (m_walk_counter > 0 && m_facing_direction != direction)
		{
			return;
		}

		// If we're not facing the direction we need to, face it first but do not move
		if (m_facing_direction != direction)
		{
			m_animated_sprite->set_animation(idleAnim);
			m_facing_direction = direction;
			m_movement_state = PlayerMovementState::Idle;
			return;
		}

		// If we're already facing the same direction, and we're already walking
		// there's nothing for us to do and we can just continue with the current animation
		if (m_movement_state == PlayerMovementState::Walking)
		{
			return;
		}

		// If we are already facing the desired direction but we're not moving yet
		// start moving now
		m_movement_state = PlayerMovementState::Walking;
		m_animated_sprite->set_animation(walkAnim);
	}

	void PlayerCharacter::move_up()
	{
		move(rex::Direction::North, UpIdleAnim, UpWalkAnim);
	}
	void PlayerCharacter::move_down()
	{
		move(rex::Direction::South, DownIdleAnim, DownWalkAnim);
	}
	void PlayerCharacter::move_left()
	{
		move(rex::Direction::West, LeftIdleAnim, LeftWalkAnim);
	}
	void PlayerCharacter::move_right()
	{
		move(rex::Direction::East, RightIdleAnim, RightWalkAnim);
	}
	void PlayerCharacter::go_idle()
	{
		// Set the movement state but don't update the animation
		// This is because the animation might need to finish before idling is allowed
		m_movement_state = PlayerMovementState::Idle;
	}

	void PlayerCharacter::continue_movement()
	{
		switch (m_facing_direction)
		{
		case rex::Direction::North: m_pos.y -= m_speed;	break;
		case rex::Direction::East:  m_pos.x += m_speed;	break;
		case rex::Direction::South: m_pos.y += m_speed;	break;
		case rex::Direction::West:  m_pos.x -= m_speed; break;
		}
	}
	void PlayerCharacter::finish_movement()
	{
		switch (m_facing_direction)
		{
		case rex::Direction::North: m_animated_sprite->set_animation(UpIdleAnim);    break;
		case rex::Direction::East:  m_animated_sprite->set_animation(RightIdleAnim); break;
		case rex::Direction::South: m_animated_sprite->set_animation(DownIdleAnim);  break;
		case rex::Direction::West:  m_animated_sprite->set_animation(LeftIdleAnim);  break;
		}
	}

	rex::PixelCoord PlayerCharacter::pos() const
	{
		return m_pos;
	}
	void PlayerCharacter::set_pos(rex::PixelCoord pos)
	{
		m_pos = pos;
	}

	bool PlayerCharacter::will_collide()
	{
		return m_movement_state != PlayerMovementState::Idle && false;
	}
	
	void PlayerCharacter::play_collision_sound()
	{
		REX_STATIC_TODO("Implement collision sound");
	}

}