<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

/** A connection point of a structure piece. */
final class Jigsaw{

	/**
	 * @param int    $front  Facing::* constant the connection points to
	 * @param string $name   what other jigsaws can ask for
	 * @param string $target name the attached jigsaw must have
	 * @param string $pool   where the attached piece comes from
	 */
	public function __construct(
		public readonly int $x,
		public readonly int $y,
		public readonly int $z,
		public readonly int $front,
		public readonly string $name,
		public readonly string $target,
		public readonly string $pool
	){}
}
