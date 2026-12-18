Feature: Respawn
  What happens when the pilot ship is destroyed.

  Scenario: A destroyed pilot ship comes back repaired at the arrival point, keeping its fuel
    Given a pilot ship holding 35 fuel whose ship blueprint has maximum structure HP of 100
    When a hit takes its structure HP to 0
    Then the ship has 100 structure HP
    And the ship holds 35 fuel
    And the ship is in the same star system
    And the ship is at rest at the arrival point of that star system, facing the star
    And the HUD flashes "ship_destroyed"

  Scenario: The star system is unchanged by a respawn
    Given a star system holding 3 asteroids, 2 raider ships and 1 fuel pod
    When the pilot ship is destroyed there
    Then the star system holds the same 3 asteroids, 2 raider ships and 1 fuel pod
    And each raider ship keeps its structure HP, its position and its velocity
