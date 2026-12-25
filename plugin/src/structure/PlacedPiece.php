<?php

declare(strict_types=1);

namespace CubiomesGen\structure;

/** A rotated template at its position in the world. */
final class PlacedPiece{

	/** stands on the surface: clear the terrain above it */
	public const CLEAR = 1;
	/** fill the gap between its floor and lower terrain */
	public const FOUNDATION = 2;
	/** every column follows the terrain (village streets); y is ignored */
	public const TERRAIN = 4;
	/** sits in water: empty space below sea level becomes water */
	public const FLOOD = 8;

	public function __construct(
		public readonly StructureTemplate $template,
		public readonly int $x,
		public readonly int $y,
		public readonly int $z,
		public readonly int $flags = 0,
		public readonly ?int $foundation = null //block state ID
	){}

	public function intersectsChunk(int $chunkX, int $chunkZ) : bool{
		$minX = $chunkX << 4;
		$minZ = $chunkZ << 4;
		return $this->x <= $minX + 15 && $this->x + $this->template->sizeX > $minX
			&& $this->z <= $minZ + 15 && $this->z + $this->template->sizeZ > $minZ;
	}
}
